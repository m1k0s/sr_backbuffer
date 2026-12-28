// The game ruin_dash plays: the rules, the state and the input, with nothing drawn. The app
// (app.c) shows the state and passes it the time and the events.
//
// The runner runs by itself along a track that winds. One button is the whole game: a press does
// what the next obstacle needs, if it is in reach, and jumps otherwise:
//
//   obstacle    press    missed
//   fence       jump     crash
//   gap         jump     fall
//   beam        slide    crash      (the slide lasts while the button is held)
//   target      kick     crash
//   arrows high slide    crash      (an archer beside the track shoots across it)
//   arrows low  jump     crash
//
// Relics along the track are picked up by running or jumping through them. The run gets faster
// the further it goes, its obstacles come closer together and then in designed patterns, harder
// ones the further it goes (patterns), and the first mistake ends it.
//
// Lengths are in steps, STEPS_PER_UNIT to a world unit; positions along the track count from
// the start of the run, which is where the runner is at distance 0. The rules see the track as a
// line: its bends (game_heading) only say which way it heads at each position, for the app. The game moves at
// TICKS_PER_SECOND ticks a second whatever the frame rate, with whole numbers only, and a run
// is the same for the same seed and presses at the same ticks.
//
// Include it with "game.h" and, in exactly one file, define RUIN_DASH_GAME_IMPLEMENTATION first.
//
// Controls (game_event): space, Enter, the up and down arrow keys and a board's buttons; a touch
// anywhere or a mouse click. Any of them starts a run. Built with -DRUIN_DASH_AUTOPLAY=1 it plays
// itself, pressing when each obstacle is best met, for looking at a run without playing it; with
// 2 it starts runs and never presses, to see them end. Built with -DRUIN_DASH_SEED=N (not 0) every
// run starts from seed N, so that runs timed on a board meet the same track.

#ifndef RUIN_DASH_GAME_H_
#define RUIN_DASH_GAME_H_

#include "app.h"
#include <stdbool.h>
#include <stdint.h>

#ifndef RUIN_DASH_AUTOPLAY
#define RUIN_DASH_AUTOPLAY 0
#endif
#ifndef RUIN_DASH_SEED
#define RUIN_DASH_SEED 0
#endif

#define TICKS_PER_SECOND 60
#define MAX_TICKS_PER_FRAME 6       // more than this behind (a slow frame, a pause) is dropped
#define STEPS_PER_UNIT 256          // the track's steps in a world unit

// The runner: its half-length along the track, and how high its middle is above its feet.
#define BODY_HALF (STEPS_PER_UNIT * 3 / 20)
#define BODY_MIDDLE (STEPS_PER_UNIT * 3 / 10)

// How long each action lasts, in ticks, and how high a jump goes.
#define JUMP_TICKS 33
#define JUMP_HEIGHT (STEPS_PER_UNIT * 7 / 10)
#define SLIDE_LEAST_TICKS 24        // a slide lasts while the button is held, between these
#define SLIDE_MOST_TICKS 72
#define KICK_TICKS 32
#define KICK_FIRST_TICK 4           // the ticks of a kick that break a target in reach of the foot
#define KICK_LAST_TICK 20
#define KICK_REACH (STEPS_PER_UNIT * 3 / 5)
#define PRESS_KEPT_TICKS 8          // a press during an action is acted on when it ends, this soon

// How far ahead an obstacle is in reach, in ticks of running at the speed of the moment.
#define REACH_TICKS 40

// The obstacles' lengths along the track and heights.
#define FENCE_LENGTH (STEPS_PER_UNIT / 4)
#define FENCE_HEIGHT (STEPS_PER_UNIT * 9 / 20)
#define GAP_LENGTH STEPS_PER_UNIT
#define ROW_LENGTH (STEPS_PER_UNIT / 2)   // a gap starts at a multiple of two of these, for the app's floor
#define BEAM_LENGTH (STEPS_PER_UNIT / 5)
#define TARGET_LENGTH (STEPS_PER_UNIT * 2 / 5)
#define ARROWS_LENGTH (STEPS_PER_UNIT / 4)
#define ARROWS_LOW_HEIGHT (STEPS_PER_UNIT * 3 / 10) // a jump clears low arrows above this

#define OBSTACLE_COUNT 24           // the obstacles kept: those just passed and those ahead
#define RELIC_COUNT 64
#define BEND_COUNT 8                // the bends kept, as the obstacles
#define HEADING_ONE 256             // a degree, in game_heading's units
#define LOOKAHEAD (STEPS_PER_UNIT * 30) // how far ahead of the runner the track is laid

typedef enum
{
    STATE_TITLE,        // the runner idles; a press starts a run
    STATE_RUN,
    STATE_CRASHED,      // hit an obstacle: the runner falls over
    STATE_FELL,         // missed a gap: the runner falls in
    STATE_OVER          // a press starts another run
} game_state_t;

typedef enum
{
    ACTION_RUN,
    ACTION_JUMP,
    ACTION_SLIDE,
    ACTION_KICK
} game_action_t;

typedef enum
{
    OBSTACLE_FENCE,
    OBSTACLE_GAP,
    OBSTACLE_BEAM,
    OBSTACLE_TARGET,
    OBSTACLE_ARROWS_HIGH,
    OBSTACLE_ARROWS_LOW,
    OBSTACLE_KINDS
} obstacle_kind_t;

typedef struct
{
    int32_t kind;           // obstacle_kind_t
    int32_t at;             // where its near edge is along the track
    int32_t length;
    int32_t broken_tick;    // a target's: the tick it was kicked, or -1
} obstacle_t;

typedef struct
{
    int32_t at;             // along the track
    int32_t height;         // above the floor
    int32_t taken_tick;     // the tick it was picked up, or -1
} relic_t;

// A bend: an arc of one radius from at for length steps, turning turn degrees, to the left when
// positive, from heading degrees left of the run's first heading. Between bends the track is
// straight.
typedef struct
{
    int32_t at;
    int32_t length;
    int32_t heading;
    int32_t turn;
} bend_t;

typedef struct
{
    game_state_t state;
    uint32_t state_ticks;       // ticks since the state began
    uint32_t tick;              // ticks since the game began
    uint32_t seed;              // the run's, which with its presses replays it
    uint32_t random;

    int32_t distance;           // how far the runner has run, in steps
    int32_t speed;              // in steps a second
    int32_t speed_remainder;    // in 1/TICKS_PER_SECOND steps

    game_action_t action;
    uint32_t action_ticks;      // ticks since the action began
    int32_t height;             // the runner's feet above the floor; below 0 falling into a gap
    bool new_best;              // the run just ended went further than any before

    uint32_t relics;            // picked up this run
    uint32_t best_distance;     // in whole units, the furthest of any run since the game began

    // A ring of obstacles in order along the track, first the oldest kept, and of relics.
    obstacle_t obstacles[OBSTACLE_COUNT];
    uint32_t obstacle_first;
    uint32_t obstacle_count;
    relic_t relics_placed[RELIC_COUNT];
    uint32_t relic_first;
    uint32_t relic_count;
    int32_t laid_to;            // how far the track is laid
    bend_t bends[BEND_COUNT];
    uint32_t bend_first;
    uint32_t bend_count;
    int32_t bent_to;            // how far the bends are laid
    int32_t bent_heading;       // the heading there, in degrees
} game_t;

extern game_t game;

static inline const obstacle_t* game_obstacle(uint32_t i)
{
    return &game.obstacles[(game.obstacle_first + i) % OBSTACLE_COUNT];
}

static inline const relic_t* game_relic(uint32_t i)
{
    return &game.relics_placed[(game.relic_first + i) % RELIC_COUNT];
}

// The run's distance in whole units, as shown.
static inline uint32_t game_units(void)
{
    return (uint32_t)(game.distance / STEPS_PER_UNIT);
}

// Which way the track heads at a position, in 1/HEADING_ONE degrees left of the run's first
// heading: from -90 to 90 degrees, so the track never turns back on itself.
int32_t game_heading(int32_t at);

// Starts the game at its title.
void game_init(void);

// Runs the ticks due since the last call.
void game_advance(void);

// Passes an event on: presses and releases of the button, from any control.
void game_event(const app_event_t* event);

#endif // RUIN_DASH_GAME_H_

// ---------------------------------------------------------------------------------------------
// The implementation.

#if defined(RUIN_DASH_GAME_IMPLEMENTATION) && !defined(RUIN_DASH_GAME_IMPLEMENTED_)
#define RUIN_DASH_GAME_IMPLEMENTED_

#include "platform.h"
#include <assert.h>
#include <string.h>

game_t game;

// The speed: from SPEED_START, up by SPEED_RISE a unit every SPEED_RISE_UNITS units run, to
// SPEED_MOST, in steps a second. A run starts at SPEED_LEAST and reaches it over SPEED_RAMP_TICKS.
#define SPEED_LEAST (STEPS_PER_UNIT * 3 / 2)
#define SPEED_START (STEPS_PER_UNIT * 7 / 2)
#define SPEED_MOST (STEPS_PER_UNIT * 8)
#define SPEED_RISE_UNITS 200
#define SPEED_RAMP_TICKS 90

// How long the player has at the least to see the next obstacle after an action ends, in ticks,
// from REACT_MOST at the start to REACT_LEAST at REACT_UNITS units.
#define REACT_MOST 40
#define REACT_LEAST 22
#define REACT_UNITS 1000

#define CRASH_TICKS 90              // from a crash or a fall to the game over
#define OVER_WAIT_TICKS 30          // and to a press starting another run

// The input: which keys and fingers are down, each a bit, and the mouse; and the tick of the
// last press not yet acted on.
static struct
{
    uint32_t keys_down;
    uint32_t fingers_down;
    bool mouse_down;
    bool pressed;
    uint32_t press_tick;
    bool autoplay_held;     // the autoplay's button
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

static bool held(void)
{
    return input.keys_down != 0 || input.fingers_down != 0 || input.mouse_down || input.autoplay_held;
}

static void state_set(game_state_t state)
{
    game.state = state;
    game.state_ticks = 0;
}

static void action_set(game_action_t action)
{
    game.action = action;
    game.action_ticks = 0;
}

// What the speed is at a distance, after the start's ramp.
static int32_t speed_at(int32_t distance)
{
    const int32_t speed = SPEED_START + distance / SPEED_RISE_UNITS;
    return speed < SPEED_MOST ? speed : SPEED_MOST;
}

static int32_t react_ticks(int32_t distance)
{
    const int32_t units = distance / STEPS_PER_UNIT;
    return units >= REACT_UNITS ? REACT_LEAST : REACT_MOST - (REACT_MOST - REACT_LEAST) * units / REACT_UNITS;
}

// What gets past an obstacle, and how long it takes, in ticks.
static game_action_t obstacle_action(int32_t kind)
{
    switch (kind)
    {
    case OBSTACLE_BEAM: case OBSTACLE_ARROWS_HIGH: return ACTION_SLIDE;
    case OBSTACLE_TARGET: return ACTION_KICK;
    default: return ACTION_JUMP;
    }
}

static int32_t action_ticks_for(int32_t kind)
{
    switch (obstacle_action(kind))
    {
    case ACTION_SLIDE: return SLIDE_LEAST_TICKS;
    case ACTION_KICK: return KICK_TICKS;
    default: return JUMP_TICKS;
    }
}

// How high a jump is a number of ticks after it began, and so at a distance along it.
static int32_t jump_height(int32_t ticks)
{
    if (ticks <= 0 || ticks >= JUMP_TICKS)
    {
        return 0;
    }
    return 4 * JUMP_HEIGHT * ticks * (JUMP_TICKS - ticks) / (JUMP_TICKS * JUMP_TICKS);
}

static void relic_add(int32_t at, int32_t height)
{
    if (game.relic_count == RELIC_COUNT)
    {
        game.relic_first = (game.relic_first + 1) % RELIC_COUNT;
        --game.relic_count;
    }
    relic_t* relic = &game.relics_placed[(game.relic_first + game.relic_count) % RELIC_COUNT];
    relic->at = at;
    relic->height = height;
    relic->taken_tick = -1;
    ++game.relic_count;
}

static void obstacle_add(int32_t kind, int32_t at, int32_t length)
{
    if (game.obstacle_count == OBSTACLE_COUNT)
    {
        game.obstacle_first = (game.obstacle_first + 1) % OBSTACLE_COUNT;
        --game.obstacle_count;
    }
    obstacle_t* obstacle = &game.obstacles[(game.obstacle_first + game.obstacle_count) % OBSTACLE_COUNT];
    obstacle->kind = kind;
    obstacle->at = at;
    obstacle->length = length;
    obstacle->broken_tick = -1;
    ++game.obstacle_count;
}

static const int32_t obstacle_lengths[OBSTACLE_KINDS] = { FENCE_LENGTH, GAP_LENGTH, BEAM_LENGTH, TARGET_LENGTH, ARROWS_LENGTH, ARROWS_LENGTH };

// Obstacles in a designed pattern, in order. Each but the first says how long the runner takes to
// it from the one before, middle to middle, in ticks, so that the pattern keeps its rhythm at any
// speed. A gap comes up to a unit later, where the floor lets it start.
#define PATTERN_MOST 4              // the most obstacles in one
#define PATTERN_LEAST_TICKS 28      // the least between two

typedef struct
{
    int32_t from_units;             // the distance it comes from
    int32_t count;
    struct
    {
        uint8_t kind;               // obstacle_kind_t
        uint8_t ticks;
    } steps[PATTERN_MOST];
} pattern_t;

// The patterns, by the distance they come from. Only the last PATTERNS_IN_PLAY of those reached
// come, so the easier ones stop as harder ones start. With 44 ticks or more between them, each
// obstacle leaves a press about as much room as it does alone, 15 ticks or more, and the pattern
// only has to be read in time. At PATTERN_LEAST_TICKS every press still has 10 ticks in which it
// works, whichever kind follows which; closer than that, some have fewer. A pattern has at most two
// archers, the slowest obstacle to draw.
#define PATTERNS_IN_PLAY 6
#define PATTERN_SINGLES 3           // one time in this many a single obstacle comes instead, a rest

static const pattern_t patterns[] = {
    { 500, 2, { { OBSTACLE_FENCE, 0 }, { OBSTACLE_BEAM, 48 } } },
    { 500, 2, { { OBSTACLE_GAP, 0 }, { OBSTACLE_GAP, 46 } } },
    { 500, 2, { { OBSTACLE_ARROWS_LOW, 0 }, { OBSTACLE_TARGET, 48 } } },
    { 600, 2, { { OBSTACLE_BEAM, 0 }, { OBSTACLE_FENCE, 46 } } },
    { 700, 2, { { OBSTACLE_TARGET, 0 }, { OBSTACLE_GAP, 46 } } },
    { 800, 3, { { OBSTACLE_FENCE, 0 }, { OBSTACLE_FENCE, 44 }, { OBSTACLE_BEAM, 44 } } },
    { 900, 3, { { OBSTACLE_ARROWS_HIGH, 0 }, { OBSTACLE_ARROWS_LOW, 44 }, { OBSTACLE_TARGET, 44 } } },
    { 1000, 3, { { OBSTACLE_GAP, 0 }, { OBSTACLE_GAP, 38 }, { OBSTACLE_BEAM, 38 } } },
    { 1100, 3, { { OBSTACLE_BEAM, 0 }, { OBSTACLE_FENCE, 36 }, { OBSTACLE_BEAM, 36 } } },
    { 1200, 3, { { OBSTACLE_ARROWS_LOW, 0 }, { OBSTACLE_TARGET, 36 }, { OBSTACLE_ARROWS_HIGH, 36 } } },
    { 1300, 3, { { OBSTACLE_FENCE, 0 }, { OBSTACLE_TARGET, 34 }, { OBSTACLE_GAP, 34 } } },
    { 1400, 3, { { OBSTACLE_TARGET, 0 }, { OBSTACLE_TARGET, 34 }, { OBSTACLE_FENCE, 34 } } },
    { 1500, 4, { { OBSTACLE_GAP, 0 }, { OBSTACLE_GAP, 30 }, { OBSTACLE_GAP, 30 }, { OBSTACLE_BEAM, 34 } } },
    { 1600, 4, { { OBSTACLE_FENCE, 0 }, { OBSTACLE_BEAM, 32 }, { OBSTACLE_FENCE, 32 }, { OBSTACLE_BEAM, 32 } } },
    { 1800, 4, { { OBSTACLE_ARROWS_LOW, 0 }, { OBSTACLE_ARROWS_HIGH, 30 }, { OBSTACLE_TARGET, 32 }, { OBSTACLE_GAP, 32 } } },
    { 2000, 4, { { OBSTACLE_FENCE, 0 }, { OBSTACLE_FENCE, 30 }, { OBSTACLE_TARGET, 30 }, { OBSTACLE_BEAM, 28 } } },
};
#define PATTERNS_COUNT ((int32_t)(sizeof(patterns) / sizeof(patterns[0])))

// One of the patterns in play at a distance, at which there is at least one.
static const pattern_t* pattern_pick(int32_t units)
{
    int32_t reached = 0;
    while (reached < PATTERNS_COUNT && patterns[reached].from_units <= units)
    {
        ++reached;
    }
    assert(reached > 0);
    const int32_t in_play = reached < PATTERNS_IN_PLAY ? reached : PATTERNS_IN_PLAY;
    return &patterns[reached - 1 - random_below(in_play)];
}

// Lays an obstacle with its near edge at start, a gap where the floor next lets one start, and
// half the time relics with it. Returns where its near edge is.
static int32_t obstacle_lay(int32_t kind, int32_t start, int32_t speed)
{
    if (kind == OBSTACLE_GAP)
    {
        start = (start + 2 * ROW_LENGTH - 1) / (2 * ROW_LENGTH) * (2 * ROW_LENGTH);
    }
    obstacle_add(kind, start, obstacle_lengths[kind]);

    // The relics: over a jump along its arc, taken off so that it peaks over the middle; under a
    // beam, low.
    if (random_below(2) == 0)
    {
        const int32_t middle = start + obstacle_lengths[kind] / 2;
        if (obstacle_action(kind) == ACTION_JUMP)
        {
            for (int32_t i = -1; i <= 1; ++i)
            {
                const int32_t ticks = JUMP_TICKS / 2 + i * JUMP_TICKS / 4;
                relic_add(middle + i * (JUMP_TICKS / 4) * speed / TICKS_PER_SECOND, BODY_MIDDLE + jump_height(ticks));
            }
        }
        else if (obstacle_action(kind) == ACTION_SLIDE)
        {
            relic_add(middle, BODY_MIDDLE / 2);
        }
    }
    return start;
}

// Lays the track on from laid_to: what comes next, and the room after it. What the distance
// allows: one kind at a time and wide spaces at first, every kind closer together later, then
// patterns.
static void track_lay(void)
{
    const int32_t at = game.laid_to;
    const int32_t units = at / STEPS_PER_UNIT;
    const int32_t speed = speed_at(at);
    // The kinds unlocked so far: fences and gaps first, then beams, then targets, then archers.
    const int32_t kinds = units < 60 ? 2 : units < 120 ? 3 : units < 180 ? 4 : OBSTACLE_KINDS;
    // Room before it, as ticks of running: empty track at first, less later.
    const int32_t spare_ticks = units < 200 ? 30 + random_below(60) : units < 500 ? 10 + random_below(40) : random_below(30);
    int32_t start = at + spare_ticks * speed / TICKS_PER_SECOND;

    // Now and then a stretch with only relics, on the floor.
    if (units > 20 && random_below(5) == 0)
    {
        const int32_t count = 3 + random_below(3);
        for (int32_t i = 0; i < count; ++i)
        {
            relic_add(start + i * STEPS_PER_UNIT / 2, BODY_MIDDLE);
        }
        game.laid_to = start + count * STEPS_PER_UNIT / 2;
        return;
    }

    int32_t kind;
    if (units >= patterns[0].from_units && random_below(PATTERN_SINGLES) != 0)
    {
        const pattern_t* pattern = pattern_pick(units);
        kind = pattern->steps[0].kind;
        start = obstacle_lay(kind, start, speed);
        for (int32_t i = 1; i < pattern->count; ++i)
        {
            const int32_t ticks = pattern->steps[i].ticks;
            assert(ticks >= PATTERN_LEAST_TICKS);
            const int32_t middle = start + obstacle_lengths[kind] / 2 + ticks * speed / TICKS_PER_SECOND;
            kind = pattern->steps[i].kind;
            start = obstacle_lay(kind, middle - obstacle_lengths[kind] / 2, speed);
        }
    }
    else
    {
        kind = random_below(kinds);
        start = obstacle_lay(kind, start, speed);
    }

    // Then the room for the action and to see the next one coming.
    const int32_t recover_ticks = action_ticks_for(kind) + react_ticks(at);
    game.laid_to = start + obstacle_lengths[kind] + recover_ticks * speed / TICKS_PER_SECOND;
}

// Bends: a straight stretch, then an arc of 30 to 90 degrees with a radius of BEND_RADIUS_LEAST
// units and up to BEND_RADIUS_MORE more, turning whichever way keeps the heading within 90
// degrees of the first. The straights shorten after BEND_CLOSER_UNITS.
#define BEND_FIRST_UNITS 20
#define BEND_RADIUS_LEAST 18
#define BEND_RADIUS_MORE 12
#define BEND_CLOSER_UNITS 300

static void bend_lay(void)
{
    const int32_t units = game.bent_to / STEPS_PER_UNIT;
    const int32_t straight = STEPS_PER_UNIT * (units < BEND_CLOSER_UNITS ? 8 + random_below(24) : 2 + random_below(14));
    int32_t turn = 30 + 15 * random_below(5);
    if (game.bent_heading + turn > 90 || (game.bent_heading - turn >= -90 && random_below(2) == 0))
    {
        turn = -turn;
    }
    const int32_t radius = STEPS_PER_UNIT * (BEND_RADIUS_LEAST + random_below(BEND_RADIUS_MORE + 1));
    // The arc's length, radius * turn * pi / 180, pi / 180 as 71 / 4068.
    const int32_t length = radius * (turn < 0 ? -turn : turn) * 71 / 4068;
    if (game.bend_count == BEND_COUNT)
    {
        game.bend_first = (game.bend_first + 1) % BEND_COUNT;
        --game.bend_count;
    }
    bend_t* bend = &game.bends[(game.bend_first + game.bend_count) % BEND_COUNT];
    bend->at = game.bent_to + straight;
    bend->length = length;
    bend->heading = game.bent_heading;
    bend->turn = turn;
    ++game.bend_count;
    game.bent_to = bend->at + length;
    game.bent_heading += turn;
}

int32_t game_heading(int32_t at)
{
    int32_t heading = 0;
    for (uint32_t i = 0; i < game.bend_count; ++i)
    {
        const bend_t* bend = &game.bends[(game.bend_first + i) % BEND_COUNT];
        if (at < bend->at)
        {
            return bend->heading * HEADING_ONE;
        }
        if (at < bend->at + bend->length)
        {
            return bend->heading * HEADING_ONE + bend->turn * HEADING_ONE * (at - bend->at) / bend->length;
        }
        heading = bend->heading + bend->turn;
    }
    return heading * HEADING_ONE;
}

static void run_start(void)
{
    if (RUIN_DASH_SEED != 0)
    {
        game.random = RUIN_DASH_SEED;
    }
    game.seed = game.random;
    game.distance = 0;
    game.speed = SPEED_LEAST;
    game.speed_remainder = 0;
    game.height = 0;
    game.relics = 0;
    game.new_best = false;
    game.obstacle_first = game.obstacle_count = 0;
    game.relic_first = game.relic_count = 0;
    // Nothing for the first few units, while the runner gets going.
    game.laid_to = STEPS_PER_UNIT * 12;
    game.bend_first = game.bend_count = 0;
    game.bent_to = STEPS_PER_UNIT * BEND_FIRST_UNITS;
    game.bent_heading = 0;
    action_set(ACTION_RUN);
    state_set(STATE_RUN);
}

// The first obstacle not yet behind the runner, or NULL.
static obstacle_t* obstacle_next(void)
{
    for (uint32_t i = 0; i < game.obstacle_count; ++i)
    {
        obstacle_t* obstacle = &game.obstacles[(game.obstacle_first + i) % OBSTACLE_COUNT];
        if (obstacle->at + obstacle->length > game.distance - BODY_HALF)
        {
            return obstacle;
        }
    }
    return NULL;
}

// A press while running: the action of the obstacle in reach, or a jump.
static void press_act(void)
{
    const obstacle_t* next = obstacle_next();
    const int32_t reach = REACH_TICKS * game.speed / TICKS_PER_SECOND;
    action_set(next != NULL && next->at - game.distance <= reach ? obstacle_action(next->kind) : ACTION_JUMP);
}

static void run_end(game_state_t state)
{
    state_set(state);
    const uint32_t units = game_units();
    if (units > game.best_distance)
    {
        game.best_distance = units;
        game.new_best = true;
    }
}

static void run_tick(void)
{
    // The speed: ramping up to the distance's at the start.
    const int32_t ramp = SPEED_LEAST + (SPEED_START - SPEED_LEAST) * (int32_t)game.state_ticks / SPEED_RAMP_TICKS;
    const int32_t target = speed_at(game.distance);
    game.speed = ramp < target ? ramp : target;
    game.speed_remainder += game.speed;
    game.distance += game.speed_remainder / TICKS_PER_SECOND;
    game.speed_remainder %= TICKS_PER_SECOND;
    while (game.laid_to < game.distance + LOOKAHEAD)
    {
        track_lay();
    }
    while (game.bent_to < game.distance + LOOKAHEAD)
    {
        bend_lay();
    }

    // The action: each ends after its ticks, a slide when let go after its least.
    ++game.action_ticks;
    switch (game.action)
    {
    case ACTION_JUMP:
        game.height = jump_height((int32_t)game.action_ticks);
        if (game.action_ticks >= JUMP_TICKS)
        {
            action_set(ACTION_RUN);
        }
        break;
    case ACTION_SLIDE:
        if (game.action_ticks >= SLIDE_MOST_TICKS || (game.action_ticks >= SLIDE_LEAST_TICKS && !held()))
        {
            action_set(ACTION_RUN);
        }
        break;
    case ACTION_KICK:
        if (game.action_ticks >= KICK_TICKS)
        {
            action_set(ACTION_RUN);
        }
        break;
    case ACTION_RUN:
        break;
    }
    if (input.pressed && game.action == ACTION_RUN)
    {
        input.pressed = false;
        if (game.tick - input.press_tick <= PRESS_KEPT_TICKS)
        {
            press_act();
        }
    }

    // What the runner meets.
    const int32_t back = game.distance - BODY_HALF;
    const int32_t front = game.distance + BODY_HALF;
    for (uint32_t i = 0; i < game.obstacle_count; ++i)
    {
        obstacle_t* obstacle = &game.obstacles[(game.obstacle_first + i) % OBSTACLE_COUNT];
        if (obstacle->kind == OBSTACLE_TARGET && obstacle->broken_tick < 0 && game.action == ACTION_KICK &&
            game.action_ticks >= KICK_FIRST_TICK && game.action_ticks <= KICK_LAST_TICK &&
            obstacle->at - game.distance <= KICK_REACH)
        {
            obstacle->broken_tick = (int32_t)game.tick;
        }
        if (obstacle->kind == OBSTACLE_GAP)
        {
            // Over it with the feet down: the runner's middle, as a foot on either edge holds.
            if (game.distance >= obstacle->at && game.distance < obstacle->at + obstacle->length && game.height <= 0)
            {
                run_end(STATE_FELL);
                return;
            }
            continue;
        }
        if (front <= obstacle->at || back >= obstacle->at + obstacle->length)
        {
            continue;
        }
        const bool crash = obstacle->kind == OBSTACLE_FENCE ? game.height < FENCE_HEIGHT :
                           obstacle->kind == OBSTACLE_ARROWS_LOW ? game.height < ARROWS_LOW_HEIGHT :
                           obstacle->kind == OBSTACLE_TARGET ? obstacle->broken_tick < 0 :
                           game.action != ACTION_SLIDE;
        if (crash)
        {
            run_end(STATE_CRASHED);
            return;
        }
    }
    for (uint32_t i = 0; i < game.relic_count; ++i)
    {
        relic_t* relic = &game.relics_placed[(game.relic_first + i) % RELIC_COUNT];
        const int32_t along = relic->at - game.distance;
        const int32_t up = relic->height - (game.height + BODY_MIDDLE);
        if (relic->taken_tick < 0 && along > -BODY_HALF * 2 && along < BODY_HALF * 2 && up > -BODY_MIDDLE && up < BODY_MIDDLE)
        {
            relic->taken_tick = (int32_t)game.tick;
            ++game.relics;
        }
    }
}

// Presses as a good player would: when the next obstacle is where its action meets it best, a
// jump peaking over its middle and a kick reaching it early, and holds a slide until the beam is
// passed. Starts each run half a second after it can.
//
// It records nothing and draws no random numbers: each tick, before the game moves, it reads the
// next obstacle the track has placed (obstacle_next) and how far ahead it is, so it plays any
// seed. Each action has a lead distance from the game's own constants and the current speed:
//
//   jump   (JUMP_TICKS / 2) ticks of travel - length / 2   peaks over the middle
//   kick   KICK_REACH + (KICK_FIRST_TICK + 2) ticks        reaches it a little early
//   slide  BODY_HALF + 4 ticks                             held until the beam is passed
//
// It presses on the first tick at or inside the lead, or as soon as the action before ends when
// that lasts past it. Every lead leaves at least a tick's travel to spare at any speed, as the
// runner covers up to a seventh of a unit in one. The game moves at a fixed TICKS_PER_SECOND, so
// with RUIN_DASH_SEED set every run is the same.
static void autoplay(void)
{
    if (game.state != STATE_RUN)
    {
        input.autoplay_held = false;
        if ((game.state == STATE_TITLE || game.state == STATE_OVER) && game.state_ticks == OVER_WAIT_TICKS + 30)
        {
            input.pressed = true;
            input.press_tick = game.tick;
        }
        return;
    }
    if (RUIN_DASH_AUTOPLAY == 2)
    {
        return;
    }
    const obstacle_t* next = obstacle_next();
    if (input.autoplay_held && (next == NULL || obstacle_action(next->kind) != ACTION_SLIDE || next->at - game.distance > STEPS_PER_UNIT))
    {
        input.autoplay_held = false;
    }
    if (next == NULL || game.action != ACTION_RUN || input.pressed)
    {
        return;
    }
    const int32_t ahead = next->at - game.distance;
    int32_t lead;
    switch (obstacle_action(next->kind))
    {
    case ACTION_SLIDE: lead = BODY_HALF + 4 * game.speed / TICKS_PER_SECOND; break;
    case ACTION_KICK: lead = KICK_REACH + (KICK_FIRST_TICK + 2) * game.speed / TICKS_PER_SECOND; break;
    default: lead = (JUMP_TICKS / 2) * game.speed / TICKS_PER_SECOND - next->length / 2; break;
    }
    if (ahead <= lead)
    {
        input.pressed = true;
        input.press_tick = game.tick;
        input.autoplay_held = obstacle_action(next->kind) == ACTION_SLIDE;
    }
}

static void game_tick(void)
{
    ++game.tick;
    ++game.state_ticks;
    if (RUIN_DASH_AUTOPLAY)
    {
        autoplay();
    }
    switch (game.state)
    {
    case STATE_TITLE:
        if (input.pressed)
        {
            input.pressed = false;
            run_start();
        }
        break;
    case STATE_RUN:
        run_tick();
        break;
    case STATE_CRASHED:
    case STATE_FELL:
        input.pressed = false;
        if (game.state == STATE_FELL)
        {
            // Into the gap, falling faster each tick.
            game.height -= (int32_t)game.state_ticks;
        }
        if (game.state_ticks >= CRASH_TICKS)
        {
            state_set(STATE_OVER);
        }
        break;
    case STATE_OVER:
        if (input.pressed)
        {
            input.pressed = false;
            if (game.state_ticks >= OVER_WAIT_TICKS)
            {
                run_start();
            }
        }
        break;
    }
}

// The time played, in ticks: each call runs the ticks that have come due since the last.
static uint32_t last_millis;
static uint32_t tick_remainder;    // in thousandths of a tick

void game_init(void)
{
    memset(&game, 0, sizeof(game));
    memset(&input, 0, sizeof(input));
    last_millis = platform_millis();
    // Each run's seed from the time the game began and the ticks before the press.
    game.random = 0x9e3779b9u ^ last_millis;
    if (game.random == 0)
    {
        game.random = 1;
    }
    state_set(STATE_TITLE);
}

void game_advance(void)
{
    const uint32_t now = platform_millis();
    const uint32_t elapsed = now - last_millis;
    tick_remainder += (elapsed < 1000 ? elapsed : 1000) * TICKS_PER_SECOND;
    last_millis = now;
    uint32_t ticks = tick_remainder / 1000;
    tick_remainder %= 1000;
    ticks = ticks < MAX_TICKS_PER_FRAME ? ticks : MAX_TICKS_PER_FRAME;
    for (uint32_t i = 0; i < ticks; ++i)
    {
        // The title draws from the random numbers, so that each run starts from another seed.
        if (game.state != STATE_RUN)
        {
            random_next();
        }
        game_tick();
    }
}

static void press(void)
{
    input.pressed = true;
    input.press_tick = game.tick;
}

static bool key_is_button(app_key_t key)
{
    return key == APP_KEY_SPACE || key == APP_KEY_ENTER || key == APP_KEY_UP || key == APP_KEY_DOWN ||
           (key >= APP_KEY_BUTTON_1 && key <= APP_KEY_BUTTON_4);
}

void game_event(const app_event_t* event)
{
    switch (event->type)
    {
    case APP_EVENT_KEY_DOWN:
        if (key_is_button(event->key.key))
        {
            if (!event->key.repeat)
            {
                press();
            }
            input.keys_down |= 1u << (event->key.key % 32);
        }
        break;
    case APP_EVENT_KEY_UP:
        if (key_is_button(event->key.key))
        {
            input.keys_down &= ~(1u << (event->key.key % 32));
        }
        break;
    case APP_EVENT_TOUCH_DOWN:
        input.fingers_down |= 1u << event->touch.finger;
        press();
        break;
    case APP_EVENT_TOUCH_UP:
    case APP_EVENT_TOUCH_CANCEL:
        input.fingers_down &= ~(1u << event->touch.finger);
        break;
    case APP_EVENT_MOUSE_DOWN:
        if (event->mouse_button.button == APP_MOUSE_LEFT)
        {
            input.mouse_down = true;
            press();
        }
        break;
    case APP_EVENT_MOUSE_UP:
        if (event->mouse_button.button == APP_MOUSE_LEFT)
        {
            input.mouse_down = false;
        }
        break;
    case APP_EVENT_UNFOCUSED:
        // Keys down now won't report going up.
        input.keys_down = 0;
        input.mouse_down = false;
        break;
    default:
        break;
    }
}

#endif // RUIN_DASH_GAME_IMPLEMENTATION
