// A game loop over a scene graph (sr_3d_scene.h), the same on every platform: soldiers come
// through an arena's three gates for the gold trophy in its middle, and a tap knocks one out. Build
// it with an app name after the configuration, such as platforms/macos/run.sh release scene_raid
// (see AGENTS.md).
//
// All that it draws is in an asset pack, resources/raid.srpack, which Unity exported with its ids,
// raid_assets.h: Assets > Export Asset Pack... (mesh_3d_unity_exporter) of the scene arena2,
// character-soldier.prefab, weapon-sword and weapon-spear, selected together. The game takes what
// it needs from the scene, which can be rearranged in Unity:
//
// 1. The arena is a scene: its walls, lights, camera and trophy. The game finds each gate by its
//    id and the trophy by its mesh. The way from each gate to the trophy must be straight and clear.
// 2. What comes and goes is prefabs: a soldier goes under its gate, and a sword or a spear under
//    the node on the soldier's hand.
// 3. Each frame the game moves nodes, after the animations. A soldier walks down the -z of a node
//    that the game turned towards the trophy, so the rest of the game needs no directions.
// 4. The library draws all of it in one call. The game draws only the text.
//
// A soldier that is knocked out drops its weapon, which changes parent in place, then falls and
// fades. Taps are picked against a hidden box round each soldier, easier to hit than it is.
//
// The arena, its soldier and the weapons are from Mini Arena 1.1 by Kenney (www.kenney.nl, CC0:
// kenney_mini_arena_license.txt).
//
// Controls: tap or click a soldier. Space or button 1 knocks out the one nearest the trophy. Left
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

#define GATES_MAX 4                 // The most gates that the arena can have.
#define SCOPE_TARGET 2u             // The scope of what is picked: the boxes round the raiders alone. The pack's meshes have 1.
#define WALK_SPEED F(0.8f)          // Units a second.
#define RAIDER_START F(0.7f)        // How far behind its gate a raider starts,
#define RAIDER_CLEAR F(0.6f)        // how far past it the gate shuts behind it,
#define RAIDER_REACH F(0.75f)       // and how far from the trophy it stops.
#define RAIDER_CLOSE F(1.0f)        // How far from there the game knocks it out when it plays itself.
#define FADE_SECONDS F(0.6f)
#define GATE_SECONDS F(0.5f)        // How long a gate takes to open or shut.
#define GATE_RISES F(0.72f)         // How far its bars go up,
#define GATE_COVER F(0.03f)         // and how far below the top of the wall they stay.
#define GRAVITY F(4.5f)
#define WEAPON_REST F(0.03f)        // A dropped weapon's height on the ground.
#define GOLD_START 10
#define AUTOPLAY_AFTER SR_INT32_TO_FIXED(5) // The game plays itself after this many seconds without a tap.

typedef enum { GATE_WAITING, GATE_OPENING, RAIDER_WALKING, RAIDER_STRIKING, RAIDER_FALLING, RAIDER_LEAVING } lane_state_t;

// A gate and the raider it has let in, one at a time.
typedef struct
{
    lane_state_t state;
    sr_fixed_t seconds;                 // How long is left of GATE_WAITING or RAIDER_LEAVING.
    sr_3d_world_node_handle_t gate;     // The bars, which rise into the wall.
    sr_fixed_t gate_height;             // How tall they are,
    sr_fixed_t gate_top;                // how high their top can go,
    sr_fixed_t gate_open;               // and how far open they are, up to 1.
    bool gate_opens;                    // Whether they are opening, or open.
    sr_3d_world_node_handle_t place;    // Between the gate's posts, the trophy straight down its -z,
    sr_fixed_t trophy_distance;         // this far.
    sr_fixed_t ground;                  // The ground's height in the world.
    sr_3d_world_node_handle_t raider;
    sr_fixed_t walked;                  // How far the raider is past the gate.
    sr_3d_world_node_handle_t weapon;
    bool weapon_dropped;
    sr_fixed_t weapon_speed;            // How fast it falls.
} lane_t;

// A weapon, and how a hand holds it to point it down the hand's -z, ahead with the arm down.
typedef struct
{
    uint32_t id;
    int32_t turn;                       // The sine of half its turn about x, 90 degrees either way: the
                                        // sword's mesh points down from its grip, the spear's up from its end.
    sr_fixed_t grip;                    // How far along it the hand is.
} weapon_t;

#define SINE_45 ((int32_t)(0.707107 * SR_3D_QUATERNION_ONE))

static const weapon_t weapons[] =
{
    { RAID_PREFAB_WEAPON_SWORD, SINE_45, 0 },
    { RAID_PREFAB_WEAPON_SPEAR, -SINE_45, F(0.25f) },
};
#define WEAPONS_COUNT (sizeof(weapons) / sizeof(*weapons))

static sr_display_t* display;
static sr_3d_z_buffer_t* z_buffer;
static platform_file_t assets_file;
static sr_assets_t* assets;
static const sr_3d_prefab_t* raider_prefab;
static const sr_3d_prefab_t* weapon_prefabs[WEAPONS_COUNT];
static const sr_3d_mesh_t* target_mesh; // A block, 1 by 1/2 by 1, which is hidden.
static const sr_3d_scene_t* arena;
static sr_3d_world_t* world;
static sr_3d_placement_t camera_start;  // The camera as the scene has it.
static sr_3d_fog_t fog;                 // The scene's fog, further away when the camera is further back.
static lane_t lanes[GATES_MAX];
static int32_t lanes_count;
static int32_t gold = GOLD_START;
static int32_t knocked_out;
static uint32_t raiders_count;          // All that have come.
static sr_fixed_t idle_seconds;
static uint32_t last_ms;

static const sr_font_t* const font = &proggy_clean_8pt_7b;
static char text[48];
static uint32_t text_length;
static bool text_stale = true;

// The node of a raider that plays its clips.
static sr_3d_world_node_handle_t raider_body(const lane_t* lane)
{
    return sr_3d_world_instance_node(world, lane->raider, raider_prefab->animations[0].node);
}

static bool finished(sr_3d_world_node_handle_t node)
{
    return (sr_3d_world_node_animator(world, node)->events & SR_3D_ANIMATOR_FINISHED) != 0;
}

static bool can_knock_out(const lane_t* lane)
{
    return lane->state == RAIDER_WALKING || lane->state == RAIDER_STRIKING;
}

static void raider_enter(lane_t* lane)
{
    lane->raider = sr_3d_world_instantiate(world, raider_prefab, lane->place);
    assert(lane->raider != SR_3D_WORLD_NODE_NONE);
    const sr_3d_world_node_handle_t hand = sr_3d_world_node_find(world, lane->raider, RAID_NODE_HAND_RIGHT);
    const uint32_t kind = raiders_count % WEAPONS_COUNT;
    lane->weapon = sr_3d_world_instantiate(world, weapon_prefabs[kind], hand);
    assert(lane->weapon != SR_3D_WORLD_NODE_NONE);
    sr_3d_placement_t* held = &sr_3d_world_node(world, lane->weapon)->placement;
    held->rotation = (sr_3d_quaternion_t){ weapons[kind].turn, 0, 0, SINE_45 };
    held->position[2] = weapons[kind].grip;
    ++raiders_count;
    lane->weapon_dropped = false;

    const sr_3d_world_node_handle_t box = sr_3d_world_node_add(world, SR_3D_NODE_KIND_MESH, target_mesh, lane->raider);
    assert(box != SR_3D_WORLD_NODE_NONE);
    sr_3d_world_node_t* target = sr_3d_world_node(world, box);
    target->visible = false;
    target->scope = SCOPE_TARGET;
    target->placement.scale[0] = F(0.8f);
    target->placement.scale[1] = F(1.7f);
    target->placement.scale[2] = F(0.8f);

    lane->walked = -RAIDER_START;
    sr_3d_world_node(world, lane->raider)->placement.position[2] = RAIDER_START;
    sr_3d_world_node_play(world, raider_body(lane), RAID_PREFAB_CHARACTER_SOLDIER_CLIP_WALK, 0, SR_3D_PLAY_FROM_START);
}

static void raider_knock_out(lane_t* lane)
{
    sr_3d_world_node_play(world, raider_body(lane), RAID_PREFAB_CHARACTER_SOLDIER_CLIP_DIE, F(0.1f), SR_3D_PLAY_ONCE);
    // The weapon is the world's now, where the hand had it.
    sr_3d_world_node_reparent(world, lane->weapon, world->root, .in_place = true);
    lane->weapon_dropped = true;
    lane->weapon_speed = 0;
    lane->state = RAIDER_FALLING;
    ++knocked_out;
    text_stale = true;
}

static void weapon_fall(lane_t* lane, sr_fixed_t seconds)
{
    sr_3d_world_node_t* weapon = sr_3d_world_node(world, lane->weapon);
    lane->weapon_speed += SR_FIXED_MUL(GRAVITY, seconds);
    weapon->placement.position[1] -= SR_FIXED_MUL(lane->weapon_speed, seconds);
    if (weapon->placement.position[1] < lane->ground + WEAPON_REST) { weapon->placement.position[1] = lane->ground + WEAPON_REST; }
}

// Moves a gate towards open or shut. Its bars are nearly as tall as the wall, so as they rise they
// are squashed to stay under the wall's top, which hides it.
static void gate_move(lane_t* lane, sr_fixed_t seconds)
{
    const sr_fixed_t step = SR_FIXED_DIV(seconds, GATE_SECONDS);
    lane->gate_open += lane->gate_opens ? step : -step;
    if (lane->gate_open > SR_FIXED_1) { lane->gate_open = SR_FIXED_1; }
    if (lane->gate_open < 0) { lane->gate_open = 0; }
    const sr_fixed_t bottom = SR_FIXED_MUL(GATE_RISES, lane->gate_open);
    const sr_fixed_t height = lane->gate_height < lane->gate_top - bottom ? lane->gate_height : lane->gate_top - bottom;
    sr_3d_placement_t* bars = &sr_3d_world_node(world, lane->gate)->placement;
    bars->position[1] = bottom;
    bars->scale[1] = SR_FIXED_DIV(height, lane->gate_height);
}

static void lane_update(lane_t* lane, sr_fixed_t seconds)
{
    gate_move(lane, seconds);
    if (lane->weapon_dropped) { weapon_fall(lane, seconds); }
    switch (lane->state)
    {
    case GATE_WAITING:
        lane->seconds -= seconds;
        if (lane->seconds > 0) { break; }
        lane->gate_opens = true;
        lane->state = GATE_OPENING;
        break;
    case GATE_OPENING:
        if (lane->gate_open < SR_FIXED_1) { break; }
        raider_enter(lane);
        lane->state = RAIDER_WALKING;
        break;
    case RAIDER_WALKING:
        lane->walked += SR_FIXED_MUL(WALK_SPEED, seconds);
        sr_3d_world_node(world, lane->raider)->placement.position[2] = -lane->walked;
        if (lane->walked >= RAIDER_CLEAR) { lane->gate_opens = false; }
        if (lane->walked < lane->trophy_distance - RAIDER_REACH) { break; }
        sr_3d_world_node_play(world, raider_body(lane), RAID_PREFAB_CHARACTER_SOLDIER_CLIP_ATTACK_MELEE_RIGHT, F(0.1f), SR_3D_PLAY_ONCE);
        lane->state = RAIDER_STRIKING;
        break;
    case RAIDER_STRIKING:
        if (!finished(raider_body(lane))) { break; }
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
        if (!finished(raider_body(lane))) { break; }
        lane->seconds = FADE_SECONDS;
        lane->state = RAIDER_LEAVING;
        break;
    case RAIDER_LEAVING:
        lane->seconds -= seconds;
        if (lane->seconds > 0)
        {
            // Everything under the raider fades with it. A dropped weapon isn't any more.
            const uint8_t fade = (uint8_t)(255 - SR_FIXED_DIV(lane->seconds, FADE_SECONDS) * 255 / SR_FIXED_1);
            sr_3d_world_node(world, lane->raider)->fade = fade;
            if (lane->weapon_dropped) { sr_3d_world_node(world, lane->weapon)->fade = fade; }
            break;
        }
        if (lane->weapon_dropped) { sr_3d_world_node_remove(world, lane->weapon); }
        sr_3d_world_node_remove(world, lane->raider);
        lane->weapon_dropped = false;
        lane->gate_opens = false;    // It stays open for one knocked out in it.
        lane->seconds = SR_FIXED_1;
        lane->state = GATE_WAITING;
        break;
    }
}

// Knocks out the raider with the least left to walk, if that is less than within.
static void knock_out_nearest(sr_fixed_t within)
{
    lane_t* nearest = NULL;
    for (int32_t i = 0; i < lanes_count; ++i)
    {
        if (!can_knock_out(&lanes[i])) { continue; }
        const sr_fixed_t left = lanes[i].trophy_distance - RAIDER_REACH - lanes[i].walked;
        if (left < within)
        {
            within = left;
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
    for (int32_t i = 0; i < lanes_count; ++i)
    {
        if (can_knock_out(&lanes[i]) && lanes[i].raider == raider) { raider_knock_out(&lanes[i]); }
    }
}

static const void* asset_find(sr_assets_type_t type, uint32_t id)
{
    const void* asset = sr_assets_get(assets, type, id);
    assert(asset != NULL);
    return asset;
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
    raider_prefab = (const sr_3d_prefab_t*)asset_find(SR_ASSETS_TYPE_PREFAB, RAID_PREFAB_CHARACTER_SOLDIER);
    for (uint32_t i = 0; i < WEAPONS_COUNT; ++i) { weapon_prefabs[i] = (const sr_3d_prefab_t*)asset_find(SR_ASSETS_TYPE_PREFAB, weapons[i].id); }
    target_mesh = (const sr_3d_mesh_t*)asset_find(SR_ASSETS_TYPE_MESH, RAID_MESH_BLOCK);
}

// Makes the lane of a gate: its bars, which are under its posts, whose z axis goes through it.
static void lane_init(lane_t* lane, sr_3d_world_node_handle_t gate, const sr_3d_transform_t* trophy)
{
    const sr_3d_world_node_handle_t posts = sr_3d_world_node(world, gate)->parent;
    sr_3d_transform_t at;
    sr_3d_world_node_transform(world, posts, &at);
    lane->gate = gate;
    // Both meshes stand on the ground.
    const sr_3d_mesh_t* bars_mesh = (const sr_3d_mesh_t*)sr_3d_world_node(world, gate)->object;
    const sr_3d_mesh_t* posts_mesh = (const sr_3d_mesh_t*)sr_3d_world_node(world, posts)->object;
    lane->gate_height = bars_mesh->positions_center[1] + bars_mesh->positions_extents[1];
    lane->gate_top = posts_mesh->positions_center[1] + posts_mesh->positions_extents[1] - GATE_COVER;
    lane->ground = at.t[1];
    lane->place = sr_3d_world_node_add(world, SR_3D_NODE_KIND_GROUP, NULL, posts);
    assert(lane->place != SR_3D_WORLD_NODE_NONE);
    // How far the trophy is along the posts' z. They may face either way, so the place turns round
    // if it is on their +z side.
    sr_fixed_t z = 0;
    for (int32_t i = 0; i < 3; ++i) { z += SR_FIXED_MUL(trophy->t[i] - at.t[i], at.m[i][2]); }
    if (z > 0) { sr_3d_world_node(world, lane->place)->placement.rotation = (sr_3d_quaternion_t){ 0, SR_3D_QUATERNION_ONE, 0, 0 }; }
    lane->trophy_distance = z > 0 ? z : -z;
}

static void game_init(void)
{
    arena = (const sr_3d_scene_t*)asset_find(SR_ASSETS_TYPE_SCENE, RAID_SCENE_ARENA2);
    world = sr_3d_world_create(arena, display->allocator);
    assert(world != NULL);
    camera_start = sr_3d_world_node(world, world->camera)->placement;

    // The scene says where the gates and the trophy are, and how many gates.
    const void* trophy_mesh = asset_find(SR_ASSETS_TYPE_MESH, RAID_MESH_TROPHY);
    sr_3d_world_node_handle_t trophy = SR_3D_WORLD_NODE_NONE;
    sr_3d_world_node_handle_t gates[GATES_MAX];
    lanes_count = 0;
    for (sr_3d_world_node_handle_t n = world->root; n != SR_3D_WORLD_NODE_NONE; n = sr_3d_world_node_next(world, world->root, n, false))
    {
        const sr_3d_world_node_t* node = sr_3d_world_node(world, n);
        if (node->object == trophy_mesh) { trophy = n; }
        if (node->id != RAID_NODE_GATE) { continue; }
        assert(lanes_count < GATES_MAX);
        gates[lanes_count++] = n;
    }
    assert(trophy != SR_3D_WORLD_NODE_NONE && lanes_count > 0);
    sr_3d_transform_t trophy_at;
    sr_3d_world_node_transform(world, trophy, &trophy_at);
    for (int32_t i = 0; i < lanes_count; ++i)
    {
        lane_init(&lanes[i], gates[i], &trophy_at);
        lanes[i].seconds = i * F(1.3f);
    }
}

// ---------------------------------------------------------------------------------------
// The app

// A z-buffer of the backbuffer's size, and the camera where the scene has it, or as far back from
// there as shows every gate, on a tall screen, and the scene's fog where that has it.
static void resize(const sr_backbuffer_t* backbuffer)
{
    if (z_buffer != NULL) { sr_3d_z_buffer_destroy(z_buffer); }
    z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
    assert(z_buffer != NULL);

    sr_3d_world_node_t* camera = sr_3d_world_node(world, world->camera);
    camera->placement = camera_start;
    sr_3d_transform_t eye;
    sr_3d_world_node_transform(world, world->camera, &eye);
    sr_fixed_t sina, cosa;
    sr_maths_trig(((const sr_3d_node_camera_t*)camera->object)->fovy / 2, &sina, &cosa);
    sr_fixed_t back = 0;
    for (int32_t i = 0; i < lanes_count; ++i)
    {
        sr_3d_transform_t gate;
        sr_3d_world_node_transform(world, lanes[i].place, &gate);
        sr_fixed_t x = 0, z = 0;    // In the camera's space, which looks down its -z.
        for (int32_t j = 0; j < 3; ++j)
        {
            x += SR_FIXED_MUL(gate.t[j] - eye.t[j], eye.m[j][0]);
            z += SR_FIXED_MUL(gate.t[j] - eye.t[j], eye.m[j][2]);
        }
        const sr_fixed_t side = (x < 0 ? -x : x) + SR_FIXED_1;
        const sr_fixed_t distance = SR_FIXED_DIV(SR_FIXED_MUL(side, cosa), sina) * backbuffer->height / backbuffer->width;
        if (distance + z > back) { back = distance + z; }
    }
    for (int32_t i = 0; i < 3; ++i) { camera->placement.position[i] += SR_FIXED_MUL(back, eye.m[i][2]); }
    if (arena->fog != NULL)
    {
        // It goes by the depth from the camera, so this keeps it where it is in the arena.
        fog = *arena->fog;
        fog.near_distance += back;
        fog.far_distance += back;
        world->fog = &fog;
    }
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
    config->width = 320;
    config->height = 480;
    config->resize = APP_RESIZE_FOLLOW;
    config->orientation = APP_ORIENTATION_LANDSCAPE;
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
    for (int32_t i = 0; i < lanes_count; ++i) { lane_update(&lanes[i], seconds); }
    if (idle_seconds < AUTOPLAY_AFTER) { idle_seconds += seconds; }
    else { knock_out_nearest(RAIDER_CLOSE); }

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
            knock_out_nearest(SR_FIXED_MAX);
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
