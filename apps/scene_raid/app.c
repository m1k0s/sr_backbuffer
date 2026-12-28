// A game loop over a scene graph (sr_3d_scene.h), the same on every platform: raiders come
// through three gates for the gold in a chest, and a tap knocks one out. Build it with an app name
// after the configuration, such as platforms/macos/run.sh release scene_raid (see AGENTS.md).
//
// All that it draws is in an asset pack, resources/raid.srpack, which tools/assets/make_pack.py makes
// with raid_assets.h, its ids, from prefabs/raid.h.
//
// 1. The environment is a scene, the yard, as an editor would make it: its floor, chest, sun and
//    camera, and a placeholder for each gate, which the game finds by its id.
// 2. What comes and goes is prefabs of its own: a gate and its raiders go under a placeholder,
//    and a sword under a node on the raider's hand.
// 3. Each frame the game moves nodes, after the animations. A raider walks down its own
//    placeholder's -z, which the yard points at the chest, so the game needs no directions.
// 4. The library draws all of it in one call. The game draws only the text.
//
// A raider that is knocked out drops its sword, which changes parent in place, then falls and
// fades. Taps are picked against a hidden box round each raider, easier to hit than it is.
//
// The raider is character-male-g from Mini Characters 2.0 by Kenney (www.kenney.nl, CC0:
// apps/content/meshes/kenney_mini_characters_license.txt). Everything else is boxes.
//
// Controls: tap or click a raider. Space or button 1 knocks out the one nearest the chest. Left
// alone for a while, the game plays itself.

#include "sr_backbuffer.h"
#include "sr_3d.h"
#include "sr_3d_scene.h"
#include "proggy_clean_8pt_7b.h"
#include "sr_assets.h"
#include "raid_assets.h"
#include "app.h"
#include "platform.h"
#include <stdio.h>

#define F(f) SR_FLOAT_TO_FIXED(f)

// ---------------------------------------------------------------------------------------
// The game

#define GATES_COUNT 3
#define SCOPE_TARGET 2u             // The scope in the pack of what is picked: the boxes round the raiders alone.
#define WALK_SPEED F(1.6f)          // Units a second.
#define RAIDER_START F(1.4f)        // How far behind its gate a raider starts, on the gate's z,
#define RAIDER_CLEAR F(-1.0f)       // where it is through,
#define RAIDER_STOP F(-4.8f)        // and where it reaches the chest.
#define FADE_SECONDS F(0.6f)
#define GRAVITY F(9.0f)
#define SWORD_REST F(0.06f)         // A dropped sword's height on the ground.
#define GOLD_START 10
#define AUTOPLAY_AFTER SR_INT32_TO_FIXED(5) // The game plays itself after this many seconds without a tap.

typedef enum { GATE_WAITING, GATE_OPENING, RAIDER_WALKING, RAIDER_KICKING, RAIDER_FALLING, RAIDER_LEAVING } lane_state_t;

// A gate and the raider it has let in, one at a time.
typedef struct
{
    lane_state_t state;
    sr_fixed_t seconds;                 // How long is left of GATE_WAITING or RAIDER_LEAVING.
    sr_3d_world_node_handle_t place;    // The yard's placeholder.
    sr_3d_world_node_handle_t gate;
    sr_3d_world_node_handle_t raider;
    sr_3d_world_node_handle_t sword;
    bool sword_dropped;
    sr_fixed_t sword_speed;             // How fast it falls.
} lane_t;

static sr_display_t* display;
static sr_3d_z_buffer_t* z_buffer;
static platform_file_t assets_file;
static sr_assets_t* assets;
static const sr_3d_prefab_t* gate_prefab;
static const sr_3d_prefab_t* raider_prefab;
static const sr_3d_prefab_t* sword_prefab;
static uint32_t raider_hand;            // The node of every raider that its sword goes under.
static sr_3d_world_t* world;
static lane_t lanes[GATES_COUNT];
static int32_t gold = GOLD_START;
static int32_t knocked_out;
static sr_fixed_t idle_seconds;
static uint32_t last_ms;

static const sr_font_t* const font = &proggy_clean_8pt_7b;
static char text[48];
static uint32_t text_length;
static bool text_stale = true;

static bool finished(sr_3d_world_node_handle_t instance)
{
    return (sr_3d_world_node_animator(world, instance)->events & SR_3D_ANIMATOR_FINISHED) != 0;
}

static bool can_knock_out(const lane_t* lane)
{
    return lane->state == RAIDER_WALKING || lane->state == RAIDER_KICKING;
}

static void raider_enter(lane_t* lane)
{
    lane->raider = sr_3d_world_instantiate(world, raider_prefab, lane->place);
    assert(lane->raider != SR_3D_WORLD_NODE_NONE);
    lane->sword = sr_3d_world_instantiate(world, sword_prefab, sr_3d_world_instance_node(world, lane->raider, raider_hand));
    assert(lane->sword != SR_3D_WORLD_NODE_NONE);
    lane->sword_dropped = false;
    sr_3d_world_node(world, lane->raider)->placement.position[2] = RAIDER_START;
    sr_3d_world_node_play(world, lane->raider, RAID_PREFAB_RAIDER_CLIP_WALK, 0, SR_3D_PLAY_FROM_START);
}

static void raider_knock_out(lane_t* lane)
{
    sr_3d_world_node_play(world, lane->raider, RAID_PREFAB_RAIDER_CLIP_DIE, F(0.1f), SR_3D_PLAY_ONCE);
    // The sword is the world's now, where the hand had it.
    sr_3d_world_node_reparent(world, lane->sword, world->root, .in_place = true);
    lane->sword_dropped = true;
    lane->sword_speed = 0;
    lane->state = RAIDER_FALLING;
    ++knocked_out;
    text_stale = true;
}

static void sword_fall(lane_t* lane, sr_fixed_t seconds)
{
    sr_3d_world_node_t* sword = sr_3d_world_node(world, lane->sword);
    lane->sword_speed += SR_FIXED_MUL(GRAVITY, seconds);
    sword->placement.position[1] -= SR_FIXED_MUL(lane->sword_speed, seconds);
    if (sword->placement.position[1] < SWORD_REST) { sword->placement.position[1] = SWORD_REST; }
}

static void lane_update(lane_t* lane, sr_fixed_t seconds)
{
    if (lane->sword_dropped) { sword_fall(lane, seconds); }
    switch (lane->state)
    {
    case GATE_WAITING:
        lane->seconds -= seconds;
        if (lane->seconds > 0) { break; }
        sr_3d_world_node_play(world, lane->gate, RAID_PREFAB_GATE_CLIP_OPENING, 0, SR_3D_PLAY_ONCE);
        lane->state = GATE_OPENING;
        break;
    case GATE_OPENING:
        if (!finished(lane->gate)) { break; }
        raider_enter(lane);
        lane->state = RAIDER_WALKING;
        break;
    case RAIDER_WALKING:
    {
        sr_fixed_t* z = &sr_3d_world_node(world, lane->raider)->placement.position[2];
        const sr_fixed_t before = *z;
        *z -= SR_FIXED_MUL(WALK_SPEED, seconds);
        if (before > RAIDER_CLEAR && *z <= RAIDER_CLEAR) { sr_3d_world_node_play(world, lane->gate, RAID_PREFAB_GATE_CLIP_SHUTTING, 0, SR_3D_PLAY_ONCE); }
        if (*z > RAIDER_STOP) { break; }
        sr_3d_world_node_play(world, lane->raider, RAID_PREFAB_RAIDER_CLIP_ATTACK_KICK_RIGHT, F(0.1f), SR_3D_PLAY_ONCE);
        lane->state = RAIDER_KICKING;
        break;
    }
    case RAIDER_KICKING:
        if (!finished(lane->raider)) { break; }
        // It has its gold. With none left, the game starts again.
        --gold;
        if (gold == 0)
        {
            gold = GOLD_START;
            knocked_out = 0;
        }
        text_stale = true;
        lane->seconds = FADE_SECONDS;
        lane->state = RAIDER_LEAVING;
        break;
    case RAIDER_FALLING:
        if (!finished(lane->raider)) { break; }
        lane->seconds = FADE_SECONDS;
        lane->state = RAIDER_LEAVING;
        break;
    case RAIDER_LEAVING:
        lane->seconds -= seconds;
        if (lane->seconds > 0)
        {
            // Everything under the raider fades with it. A dropped sword isn't any more.
            const uint8_t fade = (uint8_t)(255 - SR_FIXED_DIV(lane->seconds, FADE_SECONDS) * 255 / SR_FIXED_1);
            sr_3d_world_node(world, lane->raider)->fade = fade;
            sr_3d_world_node(world, lane->sword)->fade = fade;
            break;
        }
        if (lane->sword_dropped) { sr_3d_world_node_remove(world, lane->sword); }
        sr_3d_world_node_remove(world, lane->raider);
        lane->sword_dropped = false;
        lane->seconds = SR_FIXED_1;
        lane->state = GATE_WAITING;
        break;
    }
}

// Knocks out the raider nearest the chest, if any has come further than from.
static void knock_out_nearest(sr_fixed_t from)
{
    lane_t* nearest = NULL;
    for (int32_t i = 0; i < GATES_COUNT; ++i)
    {
        if (!can_knock_out(&lanes[i])) { continue; }
        const sr_fixed_t z = sr_3d_world_node(world, lanes[i].raider)->placement.position[2];
        if (z < from)
        {
            from = z;
            nearest = &lanes[i];
        }
    }
    if (nearest != NULL) { raider_knock_out(nearest); }
}

// Knocks out the raider shown at a point of the last frame.
static void tap(int32_t x, int32_t y)
{
    idle_seconds = 0;
    const sr_3d_world_node_handle_t target = sr_3d_world_pick(world, SCOPE_TARGET, SR_INT32_TO_FIXED(x), SR_INT32_TO_FIXED(y), NULL);
    if (target == SR_3D_WORLD_NODE_NONE) { return; }
    const sr_3d_world_node_handle_t raider = sr_3d_world_node(world, target)->parent;
    for (int32_t i = 0; i < GATES_COUNT; ++i)
    {
        if (can_knock_out(&lanes[i]) && lanes[i].raider == raider) { raider_knock_out(&lanes[i]); }
    }
}

static const sr_3d_prefab_t* prefab_find(uint32_t id)
{
    const sr_3d_prefab_t* prefab = (const sr_3d_prefab_t*)sr_assets_get(assets, SR_ASSETS_TYPE_PREFAB, id);
    assert(prefab != NULL);
    return prefab;
}

static void assets_init(void)
{
    if (!platform_file_open(PLATFORM_FILES_RESOURCES, "raid.srpack", display->allocator, &assets_file))
    {
        platform_log("scene_raid: resources/raid.srpack is missing\n");
        assert(false);
    }
    sr_assets_error_t error;
    assets = sr_assets_load(assets_file.data, assets_file.size, display->allocator, .error = &error);
    if (assets == NULL)
    {
        char why[160];
        sr_assets_error_text(&error, why, sizeof(why));
        platform_log("scene_raid: resources/raid.srpack doesn't load: ");
        platform_log(why);
        platform_log("\n");
        assert(false);
    }
    gate_prefab = prefab_find(RAID_PREFAB_GATE);
    raider_prefab = prefab_find(RAID_PREFAB_RAIDER);
    sword_prefab = prefab_find(RAID_PREFAB_SWORD);
    raider_hand = sr_3d_prefab_node_find(raider_prefab, RAID_NODE_HAND);
}

static void game_init(void)
{
    const sr_3d_scene_t* yard = (const sr_3d_scene_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SCENE, RAID_SCENE_YARD);
    assert(yard != NULL);
    world = sr_3d_world_create(yard, display->allocator);
    assert(world != NULL);
    // The yard says where the gates go, and how many: a walk finds every node of their id.
    int32_t count = 0;
    for (sr_3d_world_node_handle_t n = world->root; n != SR_3D_WORLD_NODE_NONE; n = sr_3d_world_node_next(world, world->root, n, false))
    {
        if (sr_3d_world_node(world, n)->id != RAID_NODE_GATE) { continue; }
        assert(count < GATES_COUNT);
        lanes[count].place = n;
        lanes[count].seconds = count * F(1.3f);
        ++count;
    }
    for (int32_t i = 0; i < count; ++i)
    {
        lanes[i].gate = sr_3d_world_instantiate(world, gate_prefab, lanes[i].place);
        assert(lanes[i].gate != SR_3D_WORLD_NODE_NONE);
    }
}

// ---------------------------------------------------------------------------------------
// The app

// A z-buffer of the backbuffer's size, and the camera as near as shows the whole yard.
static void resize(const sr_backbuffer_t* backbuffer)
{
    if (z_buffer != NULL) { sr_3d_z_buffer_destroy(z_buffer); }
    z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
    assert(z_buffer != NULL);

    sr_3d_world_node_t* camera = sr_3d_world_node(world, world->camera);
    sr_fixed_t sina, cosa;
    sr_maths_trig(((const sr_3d_node_camera_t*)camera->object)->fovy / 2, &sina, &cosa);
    const sr_fixed_t for_height = SR_FIXED_DIV(SR_FIXED_MUL(F(4.4f), cosa), sina);
    const sr_fixed_t for_width = SR_FIXED_DIV(SR_FIXED_MUL(F(8.8f), cosa), sina) * backbuffer->height / backbuffer->width;
    const sr_fixed_t distance = for_height > for_width ? for_height : for_width;
    // Back along its own z, from between the chest and the back gate.
    sr_maths_trig(SR_INT32_TO_FIXED(40), &sina, &cosa);
    camera->placement.position[1] = SR_FIXED_1 / 2 + SR_FIXED_MUL(distance, sina);
    camera->placement.position[2] = SR_FIXED_MUL(distance, cosa) - F(1.6f);
}

static void draw_text(sr_backbuffer_t* backbuffer)
{
    if (text_stale)
    {
        const int length = snprintf(text, sizeof(text), "Gold %d   Knocked out %d", (int)gold, (int)knocked_out);
        text_length = length < 0 ? 0 : (uint32_t)length < sizeof(text) ? (uint32_t)length : (uint32_t)sizeof(text) - 1;
        text_stale = false;
    }
    platform_screen_t screen;
    platform_screen(&screen);
    const int32_t x = screen.inset_left + font->y_advance / 2;
    const int32_t y = screen.inset_top + font->y_advance / 2 + font->baseline;
    sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, text_length, text, (int16_t)x, (int16_t)y, 0, 0, font, SR_PIXEL_WHITE);
}

void app_configure(app_config_t* config)
{
    // A desktop's window. A board's display is its panel, whatever these say.
    config->width = 480;
    config->height = 320;
    config->resize = APP_RESIZE_FOLLOW;
}

void app_init(sr_display_t* app_display)
{
    display = app_display;
    assets_init();
    game_init();
    resize(display->backbuffer);
    last_ms = platform_millis();
}

void app_frame(void)
{
    // The time since the last frame, at most a tenth of a second (as after the app was hidden).
    const uint32_t now = platform_millis();
    const uint32_t ms = now - last_ms < 100 ? now - last_ms : 100;
    last_ms = now;
    const sr_fixed_t seconds = SR_INT32_TO_FIXED((int32_t)ms) / 1000;

    // The animations write into the nodes first, then the game.
    sr_3d_world_advance(world, seconds);
    for (int32_t i = 0; i < GATES_COUNT; ++i) { lane_update(&lanes[i], seconds); }
    if (idle_seconds < AUTOPLAY_AFTER) { idle_seconds += seconds; }
    else { knock_out_nearest(F(-3.0f)); }

    // The world writes no pixels until the text is drawn, so it goes before the wait for the last
    // frame to be sent, which prepares its meshes meanwhile.
    sr_backbuffer_t* backbuffer = display->backbuffer;
    sr_3d_world_draw(world, backbuffer, z_buffer);
    sr_display_wait(display);
    draw_text(backbuffer);
    sr_display_present(display);
}

void app_cleanup(void)
{
    sr_3d_world_destroy(world);
    world = NULL;
    sr_assets_unload(assets);
    assets = NULL;
    platform_file_close(&assets_file);
    sr_3d_z_buffer_destroy(z_buffer);
    z_buffer = NULL;
}

void app_event(const app_event_t* event)
{
    switch (event->type)
    {
    case APP_EVENT_KEY_DOWN:
        if (!event->key.repeat && (event->key.key == APP_KEY_SPACE || event->key.key == APP_KEY_BUTTON_1))
        {
            idle_seconds = 0;
            knock_out_nearest(RAIDER_CLEAR);
        }
        break;
    case APP_EVENT_MOUSE_DOWN:
        if (event->mouse_button.button == APP_MOUSE_LEFT) { tap(event->mouse_button.x, event->mouse_button.y); }
        break;
    case APP_EVENT_TOUCH_DOWN:
        tap(event->touch.x, event->touch.y);
        break;
    case APP_EVENT_RESIZED:
        // The backbuffer already has its new size.
        resize(display->backbuffer);
        break;
    case APP_EVENT_QUIT_REQUESTED:
        // A desktop's close button asks first: this app quits whenever it's asked to.
        platform_quit();
        break;
    default:
        break;
    }
}

// The other single headers' code: compiled once, in this file, after the app so that its own
// code can't lean on what the implementations include. The libraries' is apps/shared's, which
// sources.txt names: compiled once for every app, and cached across them.
#define PROGGY_CLEAN_8PT_7B_IMPLEMENTATION
#include "proggy_clean_8pt_7b.h"
