// A game loop over a scene graph (sr_3d_scene.h), the same on every platform: raiders come
// through three gates for the gold in a chest, and a tap knocks one out. Build it with an app name
// after the configuration, such as platforms/macos/run.sh release scene_raid (see AGENTS.md).
//
// 1. The environment is a prefab, the yard, as an editor would make it: its floor, chest, sun and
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
#include "noto_sans_regular_8pt_7b.h"
#include "character_male_g.h"
#include "cube.h"
#include "app.h"
#include "platform.h"
#include <stdio.h>
#include <string.h>

#define F(f) SR_FLOAT_TO_FIXED(f)
#define Q(f) ((int32_t)((f) * SR_3D_QUATERNION_ONE))

// ---------------------------------------------------------------------------------------
// The prefabs, as an exporter would write them

// The meshes: boxes 2 units across, a colour each, and the raider. They are set up from the
// shared ones in meshes_init(), so that the prefabs can be constant.
enum { BOX_FLOOR, BOX_STONE, BOX_WOOD, BOX_GOLD, BOX_STEEL, BOX_COUNT };
static const uint8_t box_colors[BOX_COUNT][3] = { { 104, 132, 88 }, { 150, 146, 140 }, { 134, 88, 50 }, { 240, 190, 60 }, { 214, 222, 232 } };
static sr_3d_mesh_t boxes[BOX_COUNT];
static sr_3d_mesh_t raider_mesh;
enum { MESH_RAIDER = BOX_COUNT, MESH_COUNT };
static const sr_3d_mesh_t* const meshes[MESH_COUNT] = { &boxes[BOX_FLOOR], &boxes[BOX_STONE], &boxes[BOX_WOOD], &boxes[BOX_GOLD], &boxes[BOX_STEEL], &raider_mesh };

// What a game finds nodes by, and what it picks: the boxes round the raiders alone.
enum { ID_GATE = 1 };
#define SCOPE_SCENERY 1u
#define SCOPE_TARGET 2u

// A node: the placement comes last, as AT() or written out.
#define NODE(kind_, object_, parent_, bone_, animation_, ...) \
    { .placement = __VA_ARGS__, .object = (object_), .parent = (parent_), .bone = (bone_), .animation = (animation_), .kind = (kind_), .scope = SCOPE_SCENERY, .alpha = 255 }
#define GROUP(parent_, ...) NODE(SR_3D_NODE_KIND_GROUP, 0, parent_, SR_3D_NODE_NO_BONE, SR_3D_PREFAB_NONE, __VA_ARGS__)
#define BOX(box_, parent_, ...) NODE(SR_3D_NODE_KIND_MESH, box_, parent_, SR_3D_NODE_NO_BONE, SR_3D_PREFAB_NONE, __VA_ARGS__)
#define ROOT SR_3D_PREFAB_NONE
#define UPRIGHT { 0, 0, 0, SR_3D_QUATERNION_ONE }
#define AT(x, y, z, sx, sy, sz) { { F(x), F(y), F(z) }, UPRIGHT, { F(sx), F(sy), F(sz) } }
#define TURNED(x, y, z, ...) { { F(x), F(y), F(z) }, __VA_ARGS__, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }

// The yard. Each gate's placeholder faces the chest, down its own -z.
#define GATE_DISTANCE 6.0f
enum { YARD_SUN, YARD_CAMERA, YARD_FLOOR, YARD_CHEST, YARD_CHEST_BODY, YARD_CHEST_LID, YARD_GATE_LEFT, YARD_GATE_BACK, YARD_GATE_RIGHT, YARD_COUNT };
#define GATE_PLACE(x, z, ...) { .placement = TURNED(x, 0, z, __VA_ARGS__), .id = ID_GATE, .scope = SCOPE_SCENERY, .parent = ROOT, .animation = SR_3D_PREFAB_NONE, .bone = SR_3D_NODE_NO_BONE, .alpha = 255 }
static const sr_3d_node_t yard_nodes[YARD_COUNT] =
{
    // 50 degrees down, from over the camera's right shoulder.
    NODE(SR_3D_NODE_KIND_LIGHT, 0, ROOT, SR_3D_NODE_NO_BONE, SR_3D_PREFAB_NONE, TURNED(0, 0, 0, { Q(-0.403058), Q(0.272532), Q(0.127084), Q(0.864361) })),
    // 40 degrees down. resize() moves it back until the yard fits.
    NODE(SR_3D_NODE_KIND_CAMERA, 0, ROOT, SR_3D_NODE_NO_BONE, SR_3D_PREFAB_NONE, TURNED(0, 8, 10, { Q(-0.342020), 0, 0, Q(0.939693) })),
    BOX(BOX_FLOOR, ROOT, AT(0, -0.1f, 3, 8.4f, 0.1f, 11.4f)),
    GROUP(ROOT, AT(0, 0, 0, 1, 1, 1)),
    BOX(BOX_WOOD, YARD_CHEST, AT(0, 0.35f, 0, 0.6f, 0.35f, 0.4f)),
    BOX(BOX_GOLD, YARD_CHEST, AT(0, 0.8f, 0, 0.64f, 0.1f, 0.44f)),
    GATE_PLACE(-GATE_DISTANCE, 0, { 0, Q(-0.707107), 0, Q(0.707107) }),
    GATE_PLACE(0, -GATE_DISTANCE, { 0, SR_3D_QUATERNION_ONE, 0, 0 }),
    GATE_PLACE(GATE_DISTANCE, 0, { 0, Q(0.707107), 0, Q(0.707107) }),
};
#define GATES_COUNT 3
#define CAMERA_FOVY 50
static const sr_3d_node_camera_t yard_camera = { .fovy = SR_INT32_TO_FIXED(CAMERA_FOVY), .near = SR_FIXED_1, .far = SR_INT32_TO_FIXED(60), .scope = SR_3D_NODE_SCOPE_ALL };
static const sr_3d_node_light_t yard_sun = { .color = { F(1.0f), F(0.96f), F(0.88f) }, .scope = SR_3D_NODE_SCOPE_ALL, .type = SR_3D_NODE_LIGHT_DIRECTIONAL };
static const sr_3d_prefab_t yard = { .nodes = yard_nodes, .meshes = meshes, .cameras = &yard_camera, .lights = &yard_sun,
    .nodes_count = YARD_COUNT, .meshes_count = MESH_COUNT, .cameras_count = 1, .lights_count = 1 };
static const sr_3d_scene_t yard_scene = { .environment = &yard, .camera = YARD_CAMERA, .clear = SR_3D_SCENE_CLEAR_COLOR, .background_color = { 52, 66, 84 } };

// A gate, whose door sinks into the ground. It rests shut, its animation's first clip.
enum { GATE_LEFT_POST, GATE_RIGHT_POST, GATE_LINTEL, GATE_DOOR, GATE_COUNT };
enum { GATE_CLIP_SHUT, GATE_CLIP_OPENING, GATE_CLIP_SHUTTING, GATE_CLIP_COUNT };
static const sr_3d_node_t gate_nodes[GATE_COUNT] =
{
    BOX(BOX_STONE, ROOT, AT(-1.0f, 1.2f, 0, 0.25f, 1.2f, 0.3f)),
    BOX(BOX_STONE, ROOT, AT(1.0f, 1.2f, 0, 0.25f, 1.2f, 0.3f)),
    BOX(BOX_STONE, ROOT, AT(0, 2.55f, 0, 1.35f, 0.2f, 0.35f)),
    BOX(BOX_WOOD, ROOT, AT(0, 1.15f, 0, 0.75f, 1.15f, 0.08f)),
};
static const sr_3d_node_channel_t gate_channels[1] = { { GATE_DOOR, SR_3D_NODE_CHANNEL_TRANSLATION, 0 } };
static const int32_t gate_frames[3][3] = { { 0, F(1.15f), 0 }, { 0, F(-1.2f), 0 }, { 0, F(1.15f), 0 } };
static const sr_3d_animation_clip_t gate_clips[GATE_CLIP_COUNT] =
{
    { .frames_per_second = SR_FIXED_1, .first_frame = 0, .frames_count = 1 },
    { .frames_per_second = SR_INT32_TO_FIXED(2), .first_frame = 0, .frames_count = 2 },
    { .frames_per_second = SR_INT32_TO_FIXED(2), .first_frame = 1, .frames_count = 2 },
};
static const sr_3d_prefab_animation_t gate_animation = { .channels = gate_channels, .frames = gate_frames[0], .clips = gate_clips,
    .channels_count = 1, .values_count = 3, .frames_count = 3, .clips_count = GATE_CLIP_COUNT, .node = SR_3D_PREFAB_NONE };
static const sr_3d_prefab_t gate_prefab = { .nodes = gate_nodes, .meshes = meshes, .animations = &gate_animation,
    .nodes_count = GATE_COUNT, .meshes_count = MESH_COUNT, .animations_count = 1 };

// A raider: the character, whose skin follows the instance's animation, the place in its hand for
// a sword, and the hidden box that taps are picked against.
enum { RAIDER_BODY, RAIDER_HAND, RAIDER_TARGET, RAIDER_COUNT };
static const sr_3d_node_t raider_nodes[RAIDER_COUNT] =
{
    NODE(SR_3D_NODE_KIND_MESH, MESH_RAIDER, ROOT, SR_3D_NODE_NO_BONE, 0, AT(0, 0, 0, 2, 2, 2)),
    // The fist, with the character at rest, its arms out to the sides.
    NODE(SR_3D_NODE_KIND_GROUP, 0, RAIDER_BODY, CHARACTER_MALE_G_BONE_ARM_RIGHT, SR_3D_PREFAB_NONE, AT(0.32f, 0.29f, -0.04f, 1, 1, 1)),
    { .placement = AT(0, 0.9f, 0, 0.8f, 1.0f, 0.8f), .object = BOX_STONE, .scope = SCOPE_TARGET, .parent = ROOT, .animation = SR_3D_PREFAB_NONE,
        .bone = SR_3D_NODE_NO_BONE, .kind = SR_3D_NODE_KIND_MESH, .flags = SR_3D_NODE_HIDDEN, .alpha = 255 },
};
// It has no channels: its clips are the mesh's, which meshes_init() gives it.
static sr_3d_prefab_animation_t raider_animation = { .node = SR_3D_PREFAB_NONE };
static const sr_3d_prefab_t raider_prefab = { .nodes = raider_nodes, .meshes = meshes, .animations = &raider_animation,
    .nodes_count = RAIDER_COUNT, .meshes_count = MESH_COUNT, .animations_count = 1 };

// A sword, from its grip along -z.
enum { SWORD_BLADE, SWORD_GUARD, SWORD_COUNT };
static const sr_3d_node_t sword_nodes[SWORD_COUNT] =
{
    BOX(BOX_STEEL, ROOT, AT(0, 0, -0.26f, 0.012f, 0.03f, 0.22f)),
    BOX(BOX_GOLD, ROOT, AT(0, 0, -0.05f, 0.02f, 0.08f, 0.02f)),
};
static const sr_3d_prefab_t sword_prefab = { .nodes = sword_nodes, .meshes = meshes, .nodes_count = SWORD_COUNT, .meshes_count = MESH_COUNT };

static void meshes_init(void)
{
    static const sr_3d_material_t matte = { .ambient = { F(0.4f), F(0.4f), F(0.4f) }, .diffuse = { F(0.6f), F(0.6f), F(0.6f) } };
    static sr_3d_submesh_t submesh;
    submesh = cube_mesh()->submeshes[0];
    submesh.material = &matte;
    for (int32_t i = 0; i < BOX_COUNT; ++i)
    {
        boxes[i] = *cube_mesh();
        boxes[i].submeshes = &submesh;
        boxes[i].vertex_colors = NULL;
        memcpy(boxes[i].color, box_colors[i], sizeof(box_colors[i]));
    }
    raider_mesh = *character_male_g_mesh();
    raider_animation.clips = raider_mesh.clips;
    raider_animation.clips_count = raider_mesh.clips_count;
    raider_animation.frames_count = raider_mesh.skin->frames_count;
}

// ---------------------------------------------------------------------------------------
// The game

#define WALK_SPEED F(1.6f)          // Units a second.
#define RAIDER_START F(1.4f)        // How far behind its gate a raider starts, on the gate's z,
#define RAIDER_CLEAR F(-1.0f)       // where it is through,
#define RAIDER_STOP F(-4.8f)        // and where it reaches the chest.
#define FADE_SECONDS F(0.6f)
#define GRAVITY F(9.0f)
#define SWORD_REST F(0.06f)         // A dropped sword's height on the ground.
#define GOLD_START 10
#define IDLE_SECONDS SR_INT32_TO_FIXED(5)   // The game plays itself after this long without a tap.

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
static sr_3d_world_t* world;
static lane_t lanes[GATES_COUNT];
static int32_t gold = GOLD_START;
static int32_t knocked_out;
static sr_fixed_t idle_seconds;
static uint32_t last_ms;

static const sr_font_t* font;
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
    lane->raider = sr_3d_world_instantiate(world, &raider_prefab, lane->place);
    assert(lane->raider != SR_3D_WORLD_NODE_NONE);
    lane->sword = sr_3d_world_instantiate(world, &sword_prefab, sr_3d_world_instance_node(world, lane->raider, RAIDER_HAND));
    assert(lane->sword != SR_3D_WORLD_NODE_NONE);
    lane->sword_dropped = false;
    sr_3d_world_node(world, lane->raider)->placement.position[2] = RAIDER_START;
    sr_3d_world_node_play(world, lane->raider, CHARACTER_MALE_G_CLIP_WALK, 0, SR_3D_PLAY_FROM_START);
}

static void raider_knock_out(lane_t* lane)
{
    sr_3d_world_node_play(world, lane->raider, CHARACTER_MALE_G_CLIP_DIE, F(0.1f), SR_3D_PLAY_ONCE);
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
        sr_3d_world_node_play(world, lane->gate, GATE_CLIP_OPENING, 0, SR_3D_PLAY_ONCE);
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
        if (before > RAIDER_CLEAR && *z <= RAIDER_CLEAR) { sr_3d_world_node_play(world, lane->gate, GATE_CLIP_SHUTTING, 0, SR_3D_PLAY_ONCE); }
        if (*z > RAIDER_STOP) { break; }
        sr_3d_world_node_play(world, lane->raider, CHARACTER_MALE_G_CLIP_ATTACK_KICK_RIGHT, F(0.1f), SR_3D_PLAY_ONCE);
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
            const uint8_t alpha = (uint8_t)(SR_FIXED_DIV(lane->seconds, FADE_SECONDS) * 255 / SR_FIXED_1);
            sr_3d_world_node(world, lane->raider)->alpha = alpha;
            sr_3d_world_node(world, lane->sword)->alpha = alpha;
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

static void game_init(void)
{
    world = sr_3d_world_create(&yard_scene, display->allocator);
    assert(world != NULL);
    // The yard says where the gates go, and how many: a walk finds every node of their id.
    int32_t count = 0;
    for (sr_3d_world_node_handle_t n = world->root; n != SR_3D_WORLD_NODE_NONE; n = sr_3d_world_node_next(world, world->root, n, false))
    {
        if (sr_3d_world_node(world, n)->id != ID_GATE) { continue; }
        assert(count < GATES_COUNT);
        lanes[count].place = n;
        lanes[count].seconds = count * F(1.3f);
        ++count;
    }
    for (int32_t i = 0; i < count; ++i)
    {
        lanes[i].gate = sr_3d_world_instantiate(world, &gate_prefab, lanes[i].place);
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

    sr_fixed_t sina, cosa;
    sr_maths_trig(SR_INT32_TO_FIXED(CAMERA_FOVY / 2), &sina, &cosa);
    const sr_fixed_t for_height = SR_FIXED_DIV(SR_FIXED_MUL(F(4.4f), cosa), sina);
    const sr_fixed_t for_width = SR_FIXED_DIV(SR_FIXED_MUL(F(8.8f), cosa), sina) * backbuffer->height / backbuffer->width;
    const sr_fixed_t distance = for_height > for_width ? for_height : for_width;
    // Back along its own z, from between the chest and the back gate.
    sr_maths_trig(SR_INT32_TO_FIXED(40), &sina, &cosa);
    sr_3d_placement_t* placement = &sr_3d_world_node(world, world->camera)->placement;
    placement->position[1] = SR_FIXED_1 / 2 + SR_FIXED_MUL(distance, sina);
    placement->position[2] = SR_FIXED_MUL(distance, cosa) - F(1.6f);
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
    font = noto_sans_regular_8pt_7b();
    meshes_init();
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
    if (idle_seconds < IDLE_SECONDS) { idle_seconds += seconds; }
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
#define NOTO_SANS_REGULAR_8PT_7B_IMPLEMENTATION
#include "noto_sans_regular_8pt_7b.h"
#define CHARACTER_MALE_G_IMPLEMENTATION
#include "character_male_g.h"
#define CUBE_IMPLEMENTATION
#include "cube.h"
