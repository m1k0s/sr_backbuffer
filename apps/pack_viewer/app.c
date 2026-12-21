// A viewer of asset packs, for the desktops: it lists the packs among its resources, loads the
// one chosen and shows its scenes, prefabs and meshes with their animations, with a hierarchy of
// the world's nodes and an inspector of the one selected. Build it with an app name after the
// configuration, such as platforms/macos/run.sh release pack_viewer (see AGENTS.md).
//
// Its packs are the .srpack files in resources/, which manifest.txt lists, as an app can't list
// a folder (platform.h). Packs written with names (make_pack.py --names) show them; others show
// their ids. To look at another pack, copy it into resources/ and build again.
//
// The world fills the window, with Nuklear's windows over it:
// - Pack: which pack, and its scenes, prefabs and meshes. One is shown at a time, in a world of
//   its own: a scene as it is, a prefab in an empty world, a mesh as a prefab of one node so that
//   a skin plays its clips. Prefabs and meshes have the viewer's own light when they have none.
// - Hierarchy: the world's nodes, as a tree. A click selects one, as does a click on the world.
// - Inspector: the node selected, its placement in thousandths, editable, and what it holds.
// - Animation: the selected node's animator, or the world's first: its clip, speed and time.
//
// The camera orbits what is shown, framed on its meshes' bounds: drag with the left button to
// turn it, with the right to move it, and scroll or pinch to move nearer. A scene with a camera
// is seen through it until Orbit is ticked.
//
// Nothing is allocated each frame: a world is made when an asset is chosen and destroyed with the
// next choice, and a pack is loaded when chosen and unloaded with the next.

#include "sr_backbuffer.h"
#include "sr_3d.h"
#include "sr_3d_scene.h"
#include "sr_assets.h"
#include "nuklear_backbuffer.h"
#include "proggy_clean_8pt_7b.h"
#include "app.h"
#include "platform.h"
#include <stdio.h>
#include <string.h>

// The packs: the names in manifest.txt that end in .srpack.
#define PACKS_MAX 32
#define PACK_NAME_MAX 64
static char packs[PACKS_MAX][PACK_NAME_MAX];
static int32_t packs_count;
static int32_t pack_index = -1;

// The pack loaded, the file it is read from in place, and why the last one chosen failed.
static platform_file_t pack_file;
static bool pack_file_open;
static sr_assets_t* assets;
static char pack_error[128];

// What is shown, and its world.
static bool shown;
static sr_assets_type_t shown_type;
static uint32_t shown_id;
static sr_3d_world_t* world;
static sr_3d_world_node_handle_t selected;
static sr_3d_world_node_handle_t viewer_light;
static bool scene_camera;           // the world has a camera node
static nk_bool orbit;               // seen through the orbit camera even so

// A mesh shown as a prefab of one node, its skin posed by an animation with no channels of its
// own, which plays the mesh's clips.
static const sr_3d_mesh_t* mesh_prefab_meshes[1];
static sr_3d_node_t mesh_prefab_nodes[2];
static sr_3d_prefab_animation_t mesh_prefab_animation;
static sr_3d_prefab_t mesh_prefab;

// The light given to a prefab or a mesh that has none: white, from the side the camera starts on.
static const sr_3d_node_light_t viewer_light_object = { .color = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 }, .type = SR_3D_NODE_LIGHT_DIRECTIONAL };

// The orbit camera: degrees round and up, how far from its target, and how large what it frames
// is, which sets how near and far it can go.
static sr_3d_camera_t camera;
static sr_fixed_t yaw;
static sr_fixed_t pitch;
static sr_fixed_t distance;
static sr_fixed_t radius;
static sr_fixed_t target[3];
#define PITCH_MAX SR_INT32_TO_FIXED(89)
#define FOVY SR_INT32_TO_FIXED(50)

// Where the camera starts: in front, a little to the side, as models face -z, and a little above.
#define YAW_START SR_INT32_TO_FIXED(-150)
#define PITCH_START SR_INT32_TO_FIXED(20)

// The animation panel's choices, kept between plays.
static nk_bool play_once;

static sr_display_t* display;
static sr_3d_z_buffer_t* z_buffer;
static uint32_t last_ms;
static const sr_font_t* const font = &proggy_clean_8pt_7b;
static struct nk_context nk;
static struct nk_user_font nk_font;

// The pointer: a drag of the world, by the button that started it, and how far it went since the
// last frame and in all. A left press that hardly moves picks a node when it goes up.
enum { DRAG_NONE, DRAG_ORBIT, DRAG_PAN };
static int32_t drag;
static int32_t drag_x, drag_y;
static int32_t drag_dx, drag_dy;
static int32_t drag_travel;
static bool double_down;                // NK_BUTTON_DOUBLE is down
static bool pick_pending;
static int32_t pick_x, pick_y;
#define PICK_TRAVEL_MAX 4

// The row heights and the windows' places, in pixels.
#define ROW 18.0f
#define PANEL_WIDTH 250
#define INSPECTOR_WIDTH 380

// ---------------------------------------------------------------------------------------------
// Names

// The name of an id, or the id in hex if the pack has no names.
static void id_text(uint32_t id, char* text, size_t size)
{
    const char* name = assets != NULL ? sr_assets_name(assets, id) : NULL;
    if (name != NULL) { snprintf(text, size, "%s", name); }
    else { snprintf(text, size, "0x%08x", (unsigned)id); }
}

// The id of an asset by its address in the pack, or 0 if it isn't one of the type's.
static uint32_t asset_id(sr_assets_type_t type, const void* object)
{
    const uint32_t count = sr_assets_count(assets, type);
    for (uint32_t i = 0; i < count; ++i)
    {
        uint32_t id;
        if (sr_assets_at(assets, type, i, &id) == object) { return id; }
    }
    return 0;
}

// A node as the hierarchy shows it: its name, else its kind, its index and its id.
static void node_text(sr_3d_world_node_handle_t handle, char* text, size_t size)
{
    static const char* const kinds[] = { "group", "mesh", "sprite", "camera", "light" };
    const sr_3d_world_node_t* node = sr_3d_world_node(world, handle);
    const char* kind = node->kind <= SR_3D_NODE_KIND_LIGHT ? kinds[node->kind] : "node";
    const uint32_t index = handle & 0xffffu;
    const char* name = node->id != 0 ? sr_assets_name(assets, node->id) : NULL;
    if (name != NULL) { snprintf(text, size, "%s", name); }
    else if (handle == world->root) { snprintf(text, size, "world"); }
    else if (handle == viewer_light) { snprintf(text, size, "viewer's light"); }
    else if (node->id != 0) { snprintf(text, size, "%s #%u (0x%08x)", kind, (unsigned)index, (unsigned)node->id); }
    else { snprintf(text, size, "%s #%u", kind, (unsigned)index); }
}

// A clip as the animation panel shows it: its name after the last /, else its index.
static void clip_text(const sr_3d_animation_clip_t* clip, uint32_t index, char* text, size_t size)
{
    const uint32_t id = asset_id(SR_ASSETS_TYPE_CLIP, clip);
    const char* name = id != 0 ? sr_assets_name(assets, id) : NULL;
    if (name != NULL)
    {
        const char* slash = strrchr(name, '/');
        snprintf(text, size, "%s", slash != NULL ? slash + 1 : name);
    }
    else { snprintf(text, size, "clip %u", (unsigned)index); }
}

// A clip's length in seconds, as the animator plays it.
static sr_fixed_t clip_duration(const sr_3d_animation_clip_t* clip)
{
    const int32_t frames = clip->frames_count - (clip->loops ? 0 : 1);
    if (clip->frame_times != NULL) { return clip->frame_times[frames]; }
    return SR_FIXED_DIV(SR_INT32_TO_FIXED(frames), clip->frames_per_second);
}

// Fixed point to thousandths and back, rounded, so that one goes there and back unchanged.
static int32_t to_thousandths(sr_fixed_t value)
{
    const int64_t scaled = (int64_t)value * 1000;
    return (int32_t)((scaled + (scaled < 0 ? -SR_FIXED_1 / 2 : SR_FIXED_1 / 2)) / SR_FIXED_1);
}

static sr_fixed_t from_thousandths(int32_t value)
{
    const int64_t scaled = (int64_t)value * SR_FIXED_1;
    return (sr_fixed_t)((scaled + (scaled < 0 ? -500 : 500)) / 1000);
}

// ---------------------------------------------------------------------------------------------
// The camera

// Points the orbit camera at the world's meshes from a little above and to the side.
static void frame_world(void)
{
    sr_fixed_t low[3] = { SR_FIXED_MAX, SR_FIXED_MAX, SR_FIXED_MAX };
    sr_fixed_t high[3] = { -SR_FIXED_MAX, -SR_FIXED_MAX, -SR_FIXED_MAX };
    bool any = false;
    for (sr_3d_world_node_handle_t n = world->root; n != SR_3D_WORLD_NODE_NONE; n = sr_3d_world_node_next(world, world->root, n, false))
    {
        const sr_3d_world_node_t* node = sr_3d_world_node(world, n);
        if (node->kind != SR_3D_NODE_KIND_MESH) { continue; }
        const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)node->object;
        sr_3d_transform_t transform;
        sr_3d_world_node_transform(world, n, &transform);
        for (int32_t corner = 0; corner < 8; ++corner)
        {
            sr_fixed_t point[3];
            sr_fixed_t placed[3];
            for (int32_t k = 0; k < 3; ++k)
            {
                point[k] = mesh->positions_center[k] + ((corner >> k) & 1 ? mesh->positions_extents[k] : -mesh->positions_extents[k]);
            }
            sr_3d_transform_point(placed, &transform, point);
            for (int32_t k = 0; k < 3; ++k)
            {
                if (placed[k] < low[k]) { low[k] = placed[k]; }
                if (placed[k] > high[k]) { high[k] = placed[k]; }
            }
        }
        any = true;
    }
    radius = SR_FIXED_1;
    memset(target, 0, sizeof(target));
    if (any)
    {
        // Half the box's longest side, and half again for its corners.
        sr_fixed_t half = 0;
        for (int32_t k = 0; k < 3; ++k)
        {
            target[k] = low[k] / 2 + high[k] / 2;
            if (high[k] / 2 - low[k] / 2 > half) { half = high[k] / 2 - low[k] / 2; }
        }
        radius = half + half / 2;
        if (radius < SR_FIXED_1 / 16) { radius = SR_FIXED_1 / 16; }
    }
    distance = radius * 3;
    yaw = YAW_START;
    pitch = PITCH_START;
}

// Moves the camera nearer (scale under 1) or further (over 1), within reach of what it frames.
static void zoom(sr_fixed_t scale)
{
    distance = SR_FIXED_MUL(distance, scale);
    if (distance < radius / 8) { distance = radius / 8; }
    if (distance > radius * 64) { distance = radius * 64; }
}

// The orbit camera on a sphere round its target, looking at it, for the backbuffer's size.
static void place_camera(const sr_backbuffer_t* backbuffer)
{
    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    sr_fixed_t near = distance / 64;
    if (near < SR_FIXED_1 / 64) { near = SR_FIXED_1 / 64; }
    sr_3d_perspective_init(&camera.projection, FOVY, SR_FIXED_DIV(camera.half_width, camera.half_height), near, distance + radius * 4);

    sr_fixed_t sin_yaw, cos_yaw, sin_pitch, cos_pitch;
    sr_maths_trig(yaw < 0 ? yaw + SR_FIXED_360 : yaw, &sin_yaw, &cos_yaw);
    sr_maths_trig(pitch < 0 ? pitch + SR_FIXED_360 : pitch, &sin_pitch, &cos_pitch);
    const sr_fixed_t level = SR_FIXED_MUL(distance, cos_pitch);
    const sr_fixed_t eye[3] = {
        target[0] + SR_FIXED_MUL(level, sin_yaw),
        target[1] + SR_FIXED_MUL(distance, sin_pitch),
        target[2] + SR_FIXED_MUL(level, cos_yaw),
    };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&camera.transform, eye, target, up);
}

// Applies the frame's drag: a turn, once round for the backbuffer's width, or a move of the
// target that keeps what is under the pointer there.
static void apply_drag(const sr_backbuffer_t* backbuffer)
{
    if (drag == DRAG_ORBIT)
    {
        yaw = (yaw - (sr_fixed_t)((int64_t)SR_INT32_TO_FIXED(drag_dx) * 360 / backbuffer->width)) % SR_FIXED_360;
        pitch += (sr_fixed_t)((int64_t)SR_INT32_TO_FIXED(drag_dy) * 360 / backbuffer->width);
        if (pitch > PITCH_MAX) { pitch = PITCH_MAX; } else if (pitch < -PITCH_MAX) { pitch = -PITCH_MAX; }
    }
    else if (drag == DRAG_PAN)
    {
        // A pixel at the target's distance: the height it sees, 2 tan 25 degrees of it, over the
        // backbuffer's.
        const sr_fixed_t pixel = (sr_fixed_t)((int64_t)distance * 933 / 1000 / backbuffer->height);
        sr_fixed_t sin_yaw, cos_yaw, sin_pitch, cos_pitch;
        sr_maths_trig(yaw < 0 ? yaw + SR_FIXED_360 : yaw, &sin_yaw, &cos_yaw);
        sr_maths_trig(pitch < 0 ? pitch + SR_FIXED_360 : pitch, &sin_pitch, &cos_pitch);
        const sr_fixed_t right[3] = { cos_yaw, 0, -sin_yaw };
        const sr_fixed_t up[3] = { -SR_FIXED_MUL(sin_pitch, sin_yaw), cos_pitch, -SR_FIXED_MUL(sin_pitch, cos_yaw) };
        for (int32_t k = 0; k < 3; ++k)
        {
            target[k] += SR_FIXED_MUL(pixel, up[k] * drag_dy - right[k] * drag_dx);
        }
    }
    drag_dx = 0;
    drag_dy = 0;
}

// ---------------------------------------------------------------------------------------------
// Packs and worlds

static void show_none(void)
{
    sr_3d_world_destroy(world);
    world = NULL;
    shown = false;
    selected = SR_3D_WORLD_NODE_NONE;
    viewer_light = SR_3D_WORLD_NODE_NONE;
    scene_camera = false;
}

// Adds the viewer's light, shining from above and to the right of where the camera starts.
static void add_viewer_light(void)
{
    viewer_light = sr_3d_world_node_add(world, SR_3D_NODE_KIND_LIGHT, &viewer_light_object, world->root);
    if (viewer_light == SR_3D_WORLD_NODE_NONE) { return; }
    sr_3d_quaternion_t down, round;
    sr_3d_quaternion_rotation(&down, -PITCH_START - SR_INT32_TO_FIXED(20), SR_FIXED_1, 0, 0);
    sr_3d_quaternion_rotation(&round, YAW_START + SR_INT32_TO_FIXED(30), 0, SR_FIXED_1, 0);
    sr_3d_quaternion_multiply(&sr_3d_world_node(world, viewer_light)->placement.rotation, &round, &down);
}

// Shows an asset of the pack in a world of its own, in place of what was shown.
static void show(sr_assets_type_t type, uint32_t id)
{
    show_none();
    const void* object = sr_assets_get(assets, type, id);
    if (object == NULL) { return; }
    const sr_3d_prefab_t* prefab = NULL;
    if (type == SR_ASSETS_TYPE_SCENE)
    {
        world = sr_3d_world_create((const sr_3d_scene_t*)object, display->allocator);
    }
    else
    {
        if (type == SR_ASSETS_TYPE_PREFAB) { prefab = (const sr_3d_prefab_t*)object; }
        else
        {
            const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)object;
            const bool posed = mesh->skin != NULL && mesh->clips_count > 0;
            mesh_prefab_meshes[0] = mesh;
            memset(mesh_prefab_nodes, 0, sizeof(mesh_prefab_nodes));
            mesh_prefab_nodes[1].kind = SR_3D_NODE_KIND_MESH;
            mesh_prefab_nodes[1].flags = posed ? SR_3D_NODE_SKIN_POSED_BY_ANIMATION : 0;
            memset(&mesh_prefab_animation, 0, sizeof(mesh_prefab_animation));
            memset(&mesh_prefab, 0, sizeof(mesh_prefab));
            mesh_prefab.nodes = mesh_prefab_nodes;
            mesh_prefab.meshes = mesh_prefab_meshes;
            mesh_prefab.animations = posed ? &mesh_prefab_animation : NULL;
            mesh_prefab.nodes_count = 2;
            mesh_prefab.meshes_count = 1;
            mesh_prefab.animations_count = posed ? 1 : 0;
            prefab = &mesh_prefab;
        }
        world = sr_3d_world_create(NULL, display->allocator);
        if (world != NULL)
        {
            world->clear = SR_3D_SCENE_CLEAR_COLOR;
            world->background_color[0] = 30;
            world->background_color[1] = 34;
            world->background_color[2] = 46;
            if (sr_3d_world_instantiate(world, prefab, world->root) == SR_3D_WORLD_NODE_NONE)
            {
                sr_3d_world_destroy(world);
                world = NULL;
            }
        }
        if (world != NULL && prefab->lights_count == 0) { add_viewer_light(); }
    }
    if (world == NULL)
    {
        snprintf(pack_error, sizeof(pack_error), "out of memory for that world");
        return;
    }
    shown = true;
    shown_type = type;
    shown_id = id;
    scene_camera = world->camera != SR_3D_WORLD_NODE_NONE;
    orbit = !scene_camera;
    frame_world();
}

static void unload_pack(void)
{
    show_none();
    sr_assets_unload(assets);
    assets = NULL;
    if (pack_file_open) { platform_file_close(&pack_file); }
    pack_file_open = false;
    pack_index = -1;
}

// Loads one of the packs and shows its first scene, else its first prefab, else its first mesh.
static void load_pack(int32_t index)
{
    unload_pack();
    pack_error[0] = 0;
    if (!platform_file_open(PLATFORM_FILES_RESOURCES, packs[index], display->allocator, &pack_file))
    {
        snprintf(pack_error, sizeof(pack_error), "%s can't be read", packs[index]);
        return;
    }
    pack_file_open = true;
    assets = sr_assets_load(pack_file.data, pack_file.size, display->allocator);
    if (assets == NULL)
    {
        snprintf(pack_error, sizeof(pack_error), "%s isn't a pack this build can load", packs[index]);
        platform_file_close(&pack_file);
        pack_file_open = false;
        return;
    }
    pack_index = index;
    static const sr_assets_type_t types[] = { SR_ASSETS_TYPE_SCENE, SR_ASSETS_TYPE_PREFAB, SR_ASSETS_TYPE_MESH };
    for (size_t t = 0; t < sizeof(types) / sizeof(*types); ++t)
    {
        uint32_t id;
        if (sr_assets_at(assets, types[t], 0, &id) != NULL)
        {
            show(types[t], id);
            return;
        }
    }
}

// The packs that manifest.txt lists: its lines that end in .srpack.
static void find_packs(void)
{
    platform_file_t manifest;
    if (!platform_file_open(PLATFORM_FILES_RESOURCES, "manifest.txt", display->allocator, &manifest))
    {
        snprintf(pack_error, sizeof(pack_error), "no manifest.txt in the resources");
        return;
    }
    const char* text = (const char*)manifest.data;
    const char* suffix = ".srpack";
    const uint32_t suffix_length = (uint32_t)strlen(suffix);
    uint32_t start = 0;
    for (uint32_t i = 0; i <= manifest.size && packs_count < PACKS_MAX; ++i)
    {
        if (i < manifest.size && text[i] != '\n') { continue; }
        const uint32_t length = i - start;
        if (length > suffix_length && length < PACK_NAME_MAX && memcmp(text + i - suffix_length, suffix, suffix_length) == 0)
        {
            memcpy(packs[packs_count], text + start, length);
            packs[packs_count][length] = 0;
            ++packs_count;
        }
        start = i + 1;
    }
    platform_file_close(&manifest);
    if (packs_count == 0) { snprintf(pack_error, sizeof(pack_error), "no .srpack in the resources"); }
}

// ---------------------------------------------------------------------------------------------
// The windows

#define WINDOW_FLAGS (NK_WINDOW_BORDER | NK_WINDOW_MOVABLE | NK_WINDOW_SCALABLE | NK_WINDOW_MINIMIZABLE | NK_WINDOW_TITLE)

// One type's assets, each a line that shows it when clicked.
static void asset_list(const char* title, sr_assets_type_t type)
{
    const uint32_t count = sr_assets_count(assets, type);
    if (count == 0) { return; }
    if (nk_tree_push_id(&nk, NK_TREE_TAB, title, NK_MAXIMIZED, (int)type))
    {
        nk_layout_row_dynamic(&nk, ROW, 1);
        for (uint32_t i = 0; i < count; ++i)
        {
            uint32_t id;
            sr_assets_at(assets, type, i, &id);
            char text[96];
            id_text(id, text, sizeof(text));
            nk_bool chosen = shown && shown_type == type && shown_id == id;
            if (nk_selectable_label(&nk, text, NK_TEXT_LEFT, &chosen) && chosen) { show(type, id); }
        }
        nk_tree_pop(&nk);
    }
}

static void pack_window(const sr_backbuffer_t* backbuffer)
{
    if (nk_begin(&nk, "Pack", nk_rect(8, 8, PANEL_WIDTH, (float)(backbuffer->height / 2 - 12)), WINDOW_FLAGS))
    {
        nk_layout_row_dynamic(&nk, ROW + 4, 1);
        if (nk_combo_begin_label(&nk, pack_index >= 0 ? packs[pack_index] : "choose a pack", nk_vec2(PANEL_WIDTH - 20, 200)))
        {
            nk_layout_row_dynamic(&nk, ROW, 1);
            for (int32_t i = 0; i < packs_count; ++i)
            {
                if (nk_combo_item_label(&nk, packs[i], NK_TEXT_LEFT) && i != pack_index) { load_pack(i); }
            }
            nk_combo_end(&nk);
        }
        if (pack_error[0] != 0)
        {
            nk_layout_row_dynamic(&nk, ROW * 2, 1);
            nk_label_colored_wrap(&nk, pack_error, nk_rgb(255, 110, 100));
        }
        if (world != NULL)
        {
            nk_layout_row_dynamic(&nk, ROW, 2);
            if (scene_camera) { nk_checkbox_label(&nk, "Orbit", &orbit); }
            else { nk_label(&nk, "", NK_TEXT_LEFT); }
            if (nk_button_label(&nk, "Frame")) { frame_world(); }
        }
        if (assets != NULL)
        {
            asset_list("Scenes", SR_ASSETS_TYPE_SCENE);
            asset_list("Prefabs", SR_ASSETS_TYPE_PREFAB);
            asset_list("Meshes", SR_ASSETS_TYPE_MESH);
        }
    }
    nk_end(&nk);
}

// A node and, if it is open, those under it.
static void hierarchy_node(sr_3d_world_node_handle_t handle, bool top)
{
    const sr_3d_world_node_t* node = sr_3d_world_node(world, handle);
    char text[96];
    node_text(handle, text, sizeof(text));
    nk_bool chosen = handle == selected;
    if (node->first_child != SR_3D_WORLD_NODE_NONE)
    {
        if (nk_tree_element_push_id(&nk, NK_TREE_NODE, text, top ? NK_MAXIMIZED : NK_MINIMIZED, &chosen, (int)(handle & 0x7fffffffu)))
        {
            for (sr_3d_world_node_handle_t child = node->first_child; child != SR_3D_WORLD_NODE_NONE; child = sr_3d_world_node(world, child)->next_sibling)
            {
                hierarchy_node(child, false);
            }
            nk_tree_element_pop(&nk);
        }
    }
    else
    {
        nk_layout_row_dynamic(&nk, ROW, 1);
        nk_selectable_label(&nk, text, NK_TEXT_LEFT, &chosen);
    }
    if (chosen && handle != selected) { selected = handle; }
}

static void hierarchy_window(const sr_backbuffer_t* backbuffer)
{
    const float top = (float)(backbuffer->height / 2 + 4);
    if (nk_begin(&nk, "Hierarchy", nk_rect(8, top, PANEL_WIDTH, (float)backbuffer->height - top - 8), WINDOW_FLAGS))
    {
        if (world != NULL) { hierarchy_node(world->root, true); }
    }
    nk_end(&nk);
}

// Three fixed-point values as thousandths, each changed when edited.
static void edit_vector(const char* const names[3], sr_fixed_t values[3], int32_t min, int32_t max)
{
    nk_layout_row_dynamic(&nk, ROW + 2, 3);
    for (int32_t k = 0; k < 3; ++k)
    {
        const int32_t was = to_thousandths(values[k]);
        int value = (int)was;
        nk_property_int(&nk, names[k], (int)min, &value, (int)max, 10, 1.0f);
        if (value != was) { values[k] = from_thousandths((int32_t)value); }
    }
}

// What a node holds, in a line or two.
static void inspect_object(const sr_3d_world_node_t* node)
{
    char name[96];
    nk_layout_row_dynamic(&nk, ROW, 1);
    switch (node->kind)
    {
    case SR_3D_NODE_KIND_GROUP:
        nk_label(&nk, "a group", NK_TEXT_LEFT);
        break;
    case SR_3D_NODE_KIND_MESH:
    {
        const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)node->object;
        const uint32_t id = asset_id(SR_ASSETS_TYPE_MESH, mesh);
        if (id != 0) { id_text(id, name, sizeof(name)); } else { snprintf(name, sizeof(name), "its own"); }
        nk_labelf(&nk, NK_TEXT_LEFT, "mesh %s", name);
        nk_labelf(&nk, NK_TEXT_LEFT, "%u vertices, %u submeshes", (unsigned)mesh->vertices_count, (unsigned)mesh->submeshes_count);
        if (mesh->skin != NULL)
        {
            nk_labelf(&nk, NK_TEXT_LEFT, "skin of %u bones, %u clips", (unsigned)mesh->skin->bones_count, (unsigned)mesh->clips_count);
        }
        break;
    }
    case SR_3D_NODE_KIND_SPRITE:
        nk_label(&nk, "a sprite", NK_TEXT_LEFT);
        nk_labelf(&nk, NK_TEXT_LEFT, "frame %u", (unsigned)node->frame);
        break;
    case SR_3D_NODE_KIND_CAMERA:
    {
        const sr_3d_node_camera_t* held = (const sr_3d_node_camera_t*)node->object;
        nk_labelf(&nk, NK_TEXT_LEFT, "camera, %s %d.%03d", held->type == 0 ? "fov" : "height",
            (int)(to_thousandths(held->fovy) / 1000), (int)(to_thousandths(held->fovy) % 1000));
        nk_labelf(&nk, NK_TEXT_LEFT, "near %d thousandths, far %d", (int)to_thousandths(held->near), (int)to_thousandths(held->far));
        break;
    }
    case SR_3D_NODE_KIND_LIGHT:
    {
        static const char* const types[] = { "ambient", "directional", "omni", "spot" };
        const sr_3d_node_light_t* held = (const sr_3d_node_light_t*)node->object;
        nk_labelf(&nk, NK_TEXT_LEFT, "%s light", held->type < 4 ? types[held->type] : "unknown");
        nk_labelf(&nk, NK_TEXT_LEFT, "colour %d %d %d thousandths", (int)to_thousandths(held->color.r), (int)to_thousandths(held->color.g),
            (int)to_thousandths(held->color.b));
        break;
    }
    default:
        break;
    }
}

static void inspector_window(const sr_backbuffer_t* backbuffer)
{
    const float left = (float)(backbuffer->width - INSPECTOR_WIDTH - 8);
    if (nk_begin(&nk, "Inspector", nk_rect(left, 8, INSPECTOR_WIDTH, (float)(backbuffer->height / 2 + 40)), WINDOW_FLAGS))
    {
        sr_3d_world_node_t* node = world != NULL ? sr_3d_world_node(world, selected) : NULL;
        if (node == NULL)
        {
            nk_layout_row_dynamic(&nk, ROW * 3, 1);
            nk_label_wrap(&nk, "Choose a node in the hierarchy, or click one in the world.");
        }
        else
        {
            char text[96];
            node_text(selected, text, sizeof(text));
            nk_layout_row_dynamic(&nk, ROW, 1);
            nk_labelf(&nk, NK_TEXT_LEFT, "%s", text);
            nk_labelf(&nk, NK_TEXT_LEFT, "id 0x%08x, scope 0x%08x", (unsigned)node->id, (unsigned)node->scope);
            if (node->bone != SR_3D_WORLD_NODE_NO_BONE) { nk_labelf(&nk, NK_TEXT_LEFT, "on bone %u of its parent", (unsigned)node->bone); }
            inspect_object(node);

            nk_layout_row_dynamic(&nk, ROW, 1);
            nk_label(&nk, "position, thousandths", NK_TEXT_LEFT);
            static const char* const position_names[3] = { "#x", "#y", "#z" };
            edit_vector(position_names, node->placement.position, -500000, 500000);

            nk_layout_row_dynamic(&nk, ROW, 1);
            const sr_3d_quaternion_t* q = &node->placement.rotation;
            const int64_t one = SR_3D_QUATERNION_ONE;
            nk_label(&nk, "rotation, thousandths", NK_TEXT_LEFT);
            nk_labelf(&nk, NK_TEXT_LEFT, "x %d  y %d  z %d  w %d", (int)((int64_t)q->x * 1000 / one), (int)((int64_t)q->y * 1000 / one),
                (int)((int64_t)q->z * 1000 / one), (int)((int64_t)q->w * 1000 / one));
            // Turns about its own axes, 15 degrees a click.
            static const char* const turns[6] = { "x-", "x+", "y-", "y+", "z-", "z+" };
            nk_layout_row_dynamic(&nk, ROW + 2, 6);
            for (int32_t t = 0; t < 6; ++t)
            {
                if (!nk_button_label(&nk, turns[t])) { continue; }
                const sr_fixed_t axis[3] = { t / 2 == 0 ? SR_FIXED_1 : 0, t / 2 == 1 ? SR_FIXED_1 : 0, t / 2 == 2 ? SR_FIXED_1 : 0 };
                sr_3d_quaternion_t turn, turned;
                sr_3d_quaternion_rotation(&turn, SR_INT32_TO_FIXED(t % 2 == 0 ? -15 : 15), axis[0], axis[1], axis[2]);
                sr_3d_quaternion_multiply(&turned, &node->placement.rotation, &turn);
                sr_3d_quaternion_normalize(&turned);
                node->placement.rotation = turned;
            }

            nk_layout_row_dynamic(&nk, ROW, 1);
            nk_label(&nk, "scale, thousandths", NK_TEXT_LEFT);
            static const char* const scale_names[3] = { "#sx", "#sy", "#sz" };
            sr_fixed_t scale[3];
            memcpy(scale, node->placement.scale, sizeof(scale));
            edit_vector(scale_names, scale, -100000, 100000);
            for (int32_t k = 0; k < 3; ++k)
            {
                if (scale[k] != 0) { node->placement.scale[k] = scale[k]; }   // none 0
            }

            nk_layout_row_dynamic(&nk, ROW, 2);
            nk_bool visible = node->visible;
            nk_bool pickable = node->pickable;
            nk_checkbox_label(&nk, "visible", &visible);
            nk_checkbox_label(&nk, "pickable", &pickable);
            node->visible = visible;
            node->pickable = pickable;
            nk_layout_row_dynamic(&nk, ROW + 2, 1);
            int fade = node->fade;
            nk_property_int(&nk, "#fade", 0, &fade, 255, 1, 1.0f);
            node->fade = (uint8_t)fade;
        }
    }
    nk_end(&nk);
}

// The selected node if it plays an animation, else the first node in the world that does.
static sr_3d_world_node_handle_t animated_node(void)
{
    if (sr_3d_world_node(world, selected) != NULL && sr_3d_world_node_animator(world, selected) != NULL) { return selected; }
    for (sr_3d_world_node_handle_t n = world->root; n != SR_3D_WORLD_NODE_NONE; n = sr_3d_world_node_next(world, world->root, n, false))
    {
        if (sr_3d_world_node_animator(world, n) != NULL) { return n; }
    }
    return SR_3D_WORLD_NODE_NONE;
}

static void animation_window(const sr_backbuffer_t* backbuffer)
{
    const float left = (float)(backbuffer->width - INSPECTOR_WIDTH - 8);
    const float top = (float)(backbuffer->height / 2 + 56);
    if (nk_begin(&nk, "Animation", nk_rect(left, top, INSPECTOR_WIDTH, (float)backbuffer->height - top - 8), WINDOW_FLAGS))
    {
        const sr_3d_world_node_handle_t node = world != NULL ? animated_node() : SR_3D_WORLD_NODE_NONE;
        sr_3d_animator_t* animator = node != SR_3D_WORLD_NODE_NONE ? sr_3d_world_node_animator(world, node) : NULL;
        if (animator == NULL || animator->clips_count == 0)
        {
            nk_layout_row_dynamic(&nk, ROW, 1);
            nk_label(&nk, "Nothing here is animated.", NK_TEXT_LEFT);
        }
        else
        {
            char text[96];
            node_text(node, text, sizeof(text));
            nk_layout_row_dynamic(&nk, ROW, 1);
            nk_labelf(&nk, NK_TEXT_LEFT, "on %s", text);

            nk_layout_row_dynamic(&nk, ROW + 4, 1);
            char clip[64];
            clip_text(&animator->clips[animator->clip], animator->clip, clip, sizeof(clip));
            if (nk_combo_begin_label(&nk, clip, nk_vec2(INSPECTOR_WIDTH - 20, 200)))
            {
                nk_layout_row_dynamic(&nk, ROW, 1);
                for (uint32_t i = 0; i < animator->clips_count; ++i)
                {
                    clip_text(&animator->clips[i], i, clip, sizeof(clip));
                    if (nk_combo_item_label(&nk, clip, NK_TEXT_LEFT))
                    {
                        sr_3d_world_node_play(world, node, i, SR_FIXED_1 / 4, play_once ? SR_3D_PLAY_ONCE : SR_3D_PLAY_FROM_START);
                    }
                }
                nk_combo_end(&nk);
            }

            nk_layout_row_dynamic(&nk, ROW + 2, 3);
            nk_bool paused = animator->paused;
            nk_checkbox_label(&nk, "pause", &paused);
            animator->paused = paused;
            nk_checkbox_label(&nk, "once", &play_once);
            if (nk_button_label(&nk, "restart"))
            {
                sr_3d_world_node_play(world, node, animator->clip, 0, play_once ? SR_3D_PLAY_ONCE : SR_3D_PLAY_FROM_START);
            }

            nk_layout_row_dynamic(&nk, ROW + 2, 1);
            int speed = (int)((int64_t)animator->speed * 100 / SR_FIXED_1);
            const int speed_was = speed;
            nk_property_int(&nk, "#speed, %", -400, &speed, 400, 10, 1.0f);
            if (speed != speed_was) { animator->speed = (sr_fixed_t)((int64_t)speed * SR_FIXED_1 / 100); }

            // The time, which a drag seeks.
            const int32_t duration = to_thousandths(clip_duration(&animator->clips[animator->clip]));
            const int32_t time_was = to_thousandths(animator->time);
            int time = (int)time_was;
            nk_layout_row_dynamic(&nk, ROW, 1);
            nk_labelf(&nk, NK_TEXT_LEFT, "%d.%03d of %d.%03d s", (int)(time_was / 1000), (int)(time_was % 1000), (int)(duration / 1000),
                (int)(duration % 1000));
            nk_layout_row_dynamic(&nk, ROW, 1);
            if (nk_slider_int(&nk, 0, &time, duration > 0 ? (int)duration : 1, 1) && time != time_was)
            {
                sr_3d_animator_seek(animator, from_thousandths((int32_t)time));
            }
        }
    }
    nk_end(&nk);
}

// ---------------------------------------------------------------------------------------------
// Input

// Nuklear takes a click when it sees a button down at the end of a frame's input, so a button
// that goes down and up between two frames, as a trackpad's tap does, would never click. Its
// going up waits for the next frame's input.
static struct
{
    bool pressed;                           // went down since nk_input_begin
    bool release;                           // goes up after the next nk_input_begin
    int32_t x, y;                           // where it went up
} input_buttons[NK_BUTTON_MAX];

static void input_button(enum nk_buttons button, int32_t x, int32_t y, bool down)
{
    if (down)
    {
        input_buttons[button].pressed = true;
        input_buttons[button].release = false;
    }
    else if (input_buttons[button].pressed)
    {
        input_buttons[button].release = true;
        input_buttons[button].x = x;
        input_buttons[button].y = y;
        return;
    }
    nk_input_button(&nk, button, (int)x, (int)y, down);
}

// Starts taking a frame's input, with the buttons that went up too soon after going down.
static void input_begin(void)
{
    nk_input_begin(&nk);
    for (int32_t b = 0; b < NK_BUTTON_MAX; ++b)
    {
        input_buttons[b].pressed = false;
        if (input_buttons[b].release)
        {
            input_buttons[b].release = false;
            nk_input_button(&nk, (enum nk_buttons)b, (int)input_buttons[b].x, (int)input_buttons[b].y, false);
        }
    }
}

// A press: Nuklear's if it is over one of its windows, otherwise the start of a drag.
static void pointer_down(int32_t x, int32_t y, int32_t kind)
{
    if (nk_window_is_any_hovered(&nk)) { return; }
    drag = kind;
    drag_x = x;
    drag_y = y;
    drag_travel = 0;
}

static void pointer_move(int32_t x, int32_t y)
{
    if (drag == DRAG_NONE) { return; }
    drag_dx += x - drag_x;
    drag_dy += y - drag_y;
    drag_travel += (x > drag_x ? x - drag_x : drag_x - x) + (y > drag_y ? y - drag_y : drag_y - y);
    drag_x = x;
    drag_y = y;
}

// A release: a left press that hardly moved picks what is under it.
static void pointer_up(int32_t x, int32_t y)
{
    if (drag == DRAG_ORBIT && drag_travel <= PICK_TRAVEL_MAX)
    {
        pick_pending = true;
        pick_x = x;
        pick_y = y;
    }
    drag = DRAG_NONE;
}

static void key(app_key_t key, bool down)
{
    switch (key)
    {
    case APP_KEY_SHIFT: nk_input_key(&nk, NK_KEY_SHIFT, down); break;
    case APP_KEY_ENTER: nk_input_key(&nk, NK_KEY_ENTER, down); break;
    case APP_KEY_TAB: nk_input_key(&nk, NK_KEY_TAB, down); break;
    case APP_KEY_BACKSPACE: nk_input_key(&nk, NK_KEY_BACKSPACE, down); break;
    case APP_KEY_DELETE: nk_input_key(&nk, NK_KEY_DEL, down); break;
    case APP_KEY_UP: nk_input_key(&nk, NK_KEY_UP, down); break;
    case APP_KEY_DOWN: nk_input_key(&nk, NK_KEY_DOWN, down); break;
    case APP_KEY_LEFT: nk_input_key(&nk, NK_KEY_LEFT, down); break;
    case APP_KEY_RIGHT: nk_input_key(&nk, NK_KEY_RIGHT, down); break;
    case APP_KEY_HOME: nk_input_key(&nk, NK_KEY_TEXT_START, down); break;
    case APP_KEY_END: nk_input_key(&nk, NK_KEY_TEXT_END, down); break;
    default: break;
    }
}

// ---------------------------------------------------------------------------------------------
// The app

static void resize(const sr_backbuffer_t* backbuffer)
{
    sr_3d_z_buffer_destroy(z_buffer);
    z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, backbuffer->display->allocator);
    assert(z_buffer != NULL);
}

void app_configure(app_config_t* config)
{
    config->width = 1024;
    config->height = 720;
    config->resize = APP_RESIZE_FOLLOW;
}

void app_init(sr_display_t* app_display)
{
    display = app_display;
    nk_backbuffer_font(&nk_font, font);
    nk_init_default(&nk, &nk_font);
    resize(display->backbuffer);
    find_packs();
    if (packs_count > 0) { load_pack(0); }
    last_ms = platform_millis();
    input_begin();                          // for the input before the first frame
}

void app_frame(void)
{
    // The time since the last frame, at most a tenth of a second (as after the app was hidden).
    const uint32_t now = platform_millis();
    const uint32_t ms = now - last_ms < 100 ? now - last_ms : 100;
    last_ms = now;
    const sr_fixed_t seconds = SR_INT32_TO_FIXED((int32_t)ms) / 1000;

    nk_input_end(&nk);
    sr_backbuffer_t* backbuffer = display->backbuffer;

    // A click picks from the last frame drawn, which is what was clicked.
    if (pick_pending && world != NULL)
    {
        const sr_3d_world_node_handle_t picked = sr_3d_world_pick(world, SR_3D_NODE_SCOPE_ALL, SR_INT32_TO_FIXED(pick_x), SR_INT32_TO_FIXED(pick_y), NULL);
        if (picked != SR_3D_WORLD_NODE_NONE) { selected = picked; }
    }
    pick_pending = false;
    apply_drag(backbuffer);

    // The windows, which may change what is shown, before it is drawn.
    pack_window(backbuffer);
    hierarchy_window(backbuffer);
    inspector_window(backbuffer);
    animation_window(backbuffer);

    // The world writes no pixels until the windows are drawn, so it goes before the wait for the
    // last frame to be sent, which prepares it meanwhile.
    if (world != NULL)
    {
        sr_3d_world_advance(world, seconds);
        place_camera(backbuffer);
        if (world->clear != SR_3D_SCENE_CLEAR_COLOR) { sr_3d_clear(backbuffer, z_buffer, sr_pack_pixel(0, 0, 0)); }
        sr_3d_world_draw(world, backbuffer, z_buffer, .camera = scene_camera && !orbit ? NULL : &camera);
    }
    else
    {
        sr_3d_clear(backbuffer, z_buffer, sr_pack_pixel(30, 34, 46));
    }
    sr_display_wait(display);
    nk_backbuffer_render(&nk, backbuffer);
    sr_display_present(display);
    input_begin();
}

void app_cleanup(void)
{
    unload_pack();
    nk_free(&nk);
    sr_3d_z_buffer_destroy(z_buffer);
    z_buffer = NULL;
}

void app_event(const app_event_t* event)
{
    switch (event->type)
    {
    case APP_EVENT_KEY_DOWN:
    case APP_EVENT_KEY_UP:
        key(event->key.key, event->type == APP_EVENT_KEY_DOWN);
        break;
    case APP_EVENT_TEXT:
        nk_input_unicode(&nk, (nk_rune)event->text.codepoint);
        break;
    case APP_EVENT_MOUSE_MOVE:
        nk_input_motion(&nk, (int)event->mouse_move.x, (int)event->mouse_move.y);
        pointer_move(event->mouse_move.x, event->mouse_move.y);
        break;
    case APP_EVENT_MOUSE_DOWN:
    case APP_EVENT_MOUSE_UP:
    {
        const app_mouse_button_event_t* b = &event->mouse_button;
        const bool down = event->type == APP_EVENT_MOUSE_DOWN;
        const enum nk_buttons button = b->button == APP_MOUSE_LEFT ? NK_BUTTON_LEFT : b->button == APP_MOUSE_RIGHT ? NK_BUTTON_RIGHT : NK_BUTTON_MIDDLE;
        // A double click's NK_BUTTON_DOUBLE goes up with the left button that it went down with.
        if (button == NK_BUTTON_LEFT && (down ? b->clicks == 2 : double_down))
        {
            double_down = down;
            input_button(NK_BUTTON_DOUBLE, b->x, b->y, down);
        }
        input_button(button, b->x, b->y, down);
        if (button == NK_BUTTON_MIDDLE) { break; }
        if (down) { pointer_down(b->x, b->y, button == NK_BUTTON_LEFT ? DRAG_ORBIT : DRAG_PAN); }
        else { pointer_up(b->x, b->y); }
        break;
    }
    case APP_EVENT_TOUCH_DOWN:
    case APP_EVENT_TOUCH_MOVE:
    case APP_EVENT_TOUCH_UP:
    case APP_EVENT_TOUCH_CANCEL:
        // The first finger as the mouse with its left button down.
        if (event->touch.finger != 0) { break; }
        nk_input_motion(&nk, (int)event->touch.x, (int)event->touch.y);
        if (event->type == APP_EVENT_TOUCH_DOWN)
        {
            input_button(NK_BUTTON_LEFT, event->touch.x, event->touch.y, true);
            pointer_down(event->touch.x, event->touch.y, DRAG_ORBIT);
        }
        else if (event->type == APP_EVENT_TOUCH_MOVE) { pointer_move(event->touch.x, event->touch.y); }
        else
        {
            input_button(NK_BUTTON_LEFT, event->touch.x, event->touch.y, false);
            if (event->type == APP_EVENT_TOUCH_UP) { pointer_up(event->touch.x, event->touch.y); } else { drag = DRAG_NONE; }
        }
        break;
    case APP_EVENT_SCROLL:
        // Over a window it scrolls that; over the world, a step nearer or further.
        if (nk_window_is_any_hovered(&nk)) { nk_input_scroll(&nk, nk_vec2(event->scroll.dx, event->scroll.dy)); }
        else if (event->scroll.dy != 0.0f) { zoom(event->scroll.dy > 0.0f ? SR_FLOAT_TO_FIXED(0.9f) : SR_FLOAT_TO_FIXED(1.1f)); }
        break;
    case APP_EVENT_ZOOM:
        zoom(event->zoom.scale > 1.0f ? SR_FLOAT_TO_FIXED(0.96f) : SR_FLOAT_TO_FIXED(1.04f));
        break;
    case APP_EVENT_RESIZED:
        // The backbuffer already has its new size.
        resize(display->backbuffer);
        break;
    case APP_EVENT_QUIT_REQUESTED:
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
