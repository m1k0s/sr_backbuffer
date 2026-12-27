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
//   a skin plays its clips, with that node selected. Prefabs and meshes have the viewer's own
//   light when they have none. Under them are the pack's sprites, materials, textures, sprite sheets and
//   fonts, named or not: a click on one opens it in the inspector, and what is shown stays. A click on
//   one of its clips plays it, on what is shown if that has it, else on the mesh, prefab or scene that does,
//   and selects and frames what it plays on. The clip that the Animation panel shows is marked.
// - Hierarchy: the world's nodes, as a tree. A click selects one, as does a click on the world. A double
//   click, on either, also frames it: the orbit camera moves to have it in the middle, as large as fits
//   between the windows, and looks the way that it or the scene's camera did. It ticks Orbit.
// - Inspector: the node selected, what it holds, a light's colour, and its placement, editable: type
//   a number or drag the letter before it. Rotations are in degrees, about z, then x, then y, as Unity's are.
//   A mesh lists its materials at the bottom: a click on one opens it below the list, editable, and
//   another closes it. An edit shows on every mesh that shares the material, until another pack is
//   loaded. One that an animation changes is the node's own copy: it shows as it is drawn, and an edit
//   is of that node alone, until another world is shown. A sprite's node has the sprite at the bottom,
//   with the frame that it shows. What an animation changes follows it, and an edit of it lasts until
//   the animation next writes it.
//   A mesh with a skin lists its bones above its materials, each with the nodes that hang from it. A click on
//   one shows how it is posed now, to read, blends between clips included, and another closes it. It chooses
//   the bone's line in the timeline too, as a click on that line opens the bone here, and the list, if its mesh is selected.
//   Or what is chosen in the pack's lists, until a node is selected: a sprite or a sheet with a picture
//   of a frame, chosen by its number or by a click on it in the sheet's, a font with its characters, and
//   a texture with a picture of any level of its mipmaps.
//   A texture's Mipmaps, there and in its materials, draws the world with them or without, to compare.
//   A pack that has none for it shows what it would look like: the viewer makes them.
// - Animation: what animates the selected node, or the world's first animator: its clip, speed and
//   time, and the clip's key frames, to look at. A timeline has a line for each node, each submesh
//   whose material and each bone of a skin that it changes: thick where they move from one key frame
//   to the next, and grey if the clip leaves them still. A click on one
//   shows its position, rotation or whatever else changes as a graph, with the numbers at the clip's
//   time or at the key frame under the pointer. Drag in the timeline's seconds, or in the graph, to
//   seek. A right click in the graph pauses at the key frame under the pointer, and a drag goes on from one to
//   the next, for the inspector to show how it is there. A bone's are those that move its vertices from where they are at rest, in the mesh's space.
//
// Cmd+Z (Ctrl+Z off the Mac) undoes the inspector's last edit, a whole drag or what was typed in a
// field at once, and shows what it was of; with shift, or Ctrl+Y, it is done again.
//
// What is selected, with what is under it, is outlined in orange over whatever is in front of it, and
// arrows at its origin show its own axes: x red, y green and z blue. Drag an arrow's tip to move it
// along that axis, or a square between two arrows to move it along both, as its position's fields do.
//
// The gizmo beside the inspector shows the world's axes as the camera sees them. A click on a cone
// turns the camera to look from there, and one on the cube or the words under it changes between
// perspective and isometric. Either ticks Orbit.
//
// The windows keep to the edges as the app's is resized, and are no larger than what they hold.
//
// The camera orbits what is shown, framed on its meshes' bounds: drag with the right button to turn
// it, with the middle one, or with shift and the right one as on a trackpad, to move it, and scroll
// or pinch to move nearer. A finger's drag turns it and its tap selects. A scene with a camera is
// seen through it until Orbit is ticked.
//
// A script (docs/scripting.md) selects a node as a click in the hierarchy does with command select NAME, the
// name as the hierarchy shows it: the first there that has it, whether those above it are open or not.
//
// A frame is drawn only when it could differ from the last: after an input, or while an animation plays
// or the camera turns.
//
// Nothing is allocated each frame: a world is made when an asset is chosen and destroyed with the
// next choice, and a pack is loaded, and what it holds listed, when chosen and unloaded
// with the next.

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
static char pack_error[256];

// Everything of a type in the pack, each once, listed as it loads: what has an id, then what is only
// reached through other assets, as the materials of a pack exported from Unity are.
typedef struct
{
    const void** items;
    uint32_t count;
    uint32_t capacity;
} pack_list_t;
static pack_list_t pack_meshes;         // sr_3d_mesh_t
static pack_list_t pack_materials;      // sr_3d_material_t
static pack_list_t pack_textures;       // sr_backbuffer_t
static uint8_t** made_mipmaps;          // for each texture, its pixels with the mipmaps that the viewer made, or NULL
static uint8_t* mipmaps_counts;         // and how many levels it has when it is drawn with them
static pack_list_t pack_sprites;        // sr_3d_sprite_t
static pack_list_t pack_sheets;         // sr_sprite_sheet_t
static pack_list_t pack_fonts;          // sr_font_t
static pack_list_t pack_clips;          // sr_3d_animation_clip_t

// What is shown, and its world.
static bool shown;
static sr_assets_type_t shown_type;
static uint32_t shown_id;
static uint32_t shown_count;           // how many assets have been, which tells their hierarchies apart
static sr_3d_world_t* world;
static sr_3d_world_node_handle_t selected;
static sr_3d_world_node_handle_t viewer_lights[2];
static bool scene_camera;           // the world has a camera node
static nk_bool orbit;               // seen through the orbit camera even so

// A mesh shown as a prefab of one node, its skin posed by an animation with no channels of its
// own, which plays the mesh's clips.
static const sr_3d_mesh_t* mesh_prefab_meshes[1];
static sr_3d_node_t mesh_prefab_nodes[2];
static sr_3d_prefab_animation_t mesh_prefab_animation;
static sr_3d_prefab_t mesh_prefab;

// The lights given to a prefab or a mesh that has none but ambient ones: a white one from the side the
// camera starts on, and a dim ambient one.
static sr_3d_node_light_t viewer_light_objects[2];

// The prefab shown, or the scene's environment.
static sr_3d_prefab_t shown_prefab;
static sr_3d_world_node_handle_t shown_instance;       // its instance in the world

// The orbit camera: degrees round and up, how far from its target, how large the world is, which sets
// how far it can go and see, and how large what it frames is, which sets how near it can go.
static sr_3d_camera_t camera;
static sr_fixed_t yaw;
static sr_fixed_t pitch;
static sr_fixed_t distance;
static sr_fixed_t radius;
static sr_fixed_t framed_radius;
#define RADIUS_MIN (SR_FIXED_1 / 16)
static sr_fixed_t target[3];
static bool isometric;              // without perspective
#define PITCH_MAX SR_INT32_TO_FIXED(90)
#define FOVY SR_INT32_TO_FIXED(50)
#define SEEN_HEIGHT_THOUSANDTHS 933     // the height seen at a distance, in thousandths of it: 2 tan(FOVY / 2)

// Where the camera starts: in front, a little to the side, as models face -z, and a little above.
#define YAW_START SR_INT32_TO_FIXED(-150)
#define PITCH_START SR_INT32_TO_FIXED(20)

// A turn of the orbit camera to one of the gizmo's views: how far it has to go, in degrees, and in
// how many milliseconds. 0 for none.
static sr_fixed_t turn_yaw;
static sr_fixed_t turn_pitch;
static int32_t turn_ms;
#define TURN_MS 250

// The animation panel's choices, kept between plays.
static nk_bool play_once;

// The timeline: a line for each node or bone that the animations played on tracks_node change, found
// when that is another, the one chosen or -1, and which of its properties the graph is of. That stays as
// others are chosen, while they have it: -1, or one that they don't, makes way for the first that changes.
typedef struct track_t track_t;
static track_t* tracks;
static int32_t tracks_count;
static sr_3d_world_node_handle_t tracks_node;
static sr_3d_world_node_handle_t tracks_selected;      // the node selected when the last one was chosen for it
static nk_uint tracks_scroll_x, tracks_scroll_y;
static int32_t track_chosen;
static int32_t track_property;

static sr_display_t* display;
static sr_3d_z_buffer_t* z_buffer;

// The outline of what is selected: a z-buffer that it alone is drawn into, then the gizmos, and from it a bit a pixel,
// set where it covers the pixel. The lowest bit of a word is its leftmost pixel. A word on either side of each row and
// OUTLINE_WIDTH rows above and below stay 0, so that every pixel's neighbours are there.
#define OUTLINE_WIDTH 2
#define OUTLINE_COLOR sr_pack_pixel(255, 102, 0)
static sr_3d_z_buffer_t* outline_z_buffer;
static sr_3d_z_buffer_t* picture_z_buffer;      // placed_texture's
static sr_3d_depth_t* outline_depths;   // read from it
static uint32_t* outline;

// The meshes to draw into that z-buffer, prepared together so that the threads share them all: up to
// OUTLINE_MESHES_MAX at a time, each with the place of a material of its own if it needs one.
#define OUTLINE_MESHES_MAX 64
static sr_3d_triangle_list_t* outline_list;
static sr_3d_mesh_instance_t outline_meshes[OUTLINE_MESHES_MAX];
static sr_3d_material_t outline_materials[OUTLINE_MESHES_MAX];
static uint32_t outline_meshes_count;
static uint32_t last_ms;

// The frames still to draw: none once nothing on the screen would change. What an input changes can
// take a frame more to show, as the windows are laid out by what the last frame's held.
#define SETTLE_FRAMES 4
static int32_t frames_due = SETTLE_FRAMES;
static const sr_font_t* const font = &proggy_clean_8pt_7b;
static struct nk_context nk;
static struct nk_user_font nk_font;

// The inspector's number fields: the node they are of, and the text of each while it is typed in.
enum { FIELD_POSITION = 0, FIELD_ROTATION = 3, FIELD_SCALE = 6, FIELD_OFFSET_FACTOR = 9, FIELD_OFFSET_UNITS = 10,
    FIELD_TEXCOORD_SCALE = 11, FIELD_TEXCOORD_OFFSET = 13, FIELDS_COUNT = 15 };
#define FIELD_TEXT_MAX 16
#define POSITION_LIMIT 500000           // how far from 0 a position goes, in thousandths
static sr_3d_world_node_handle_t inspected;
static const sr_3d_material_t* inspected_material;     // the one open in it, or NULL
static int32_t inspected_bone = -1;     // the one open in it, of the inspected node's skin, or -1
static enum nk_collapse_states bones_list = NK_MINIMIZED;       // whether the list of them is open

// The material or texture of the pack that the inspector shows while no node is selected, or NULL, and
// whether it was just chosen.
static const void* inspected_asset;
static sr_assets_type_t inspected_asset_type;
static bool inspected_asset_opened;
static int32_t inspected_frame;         // the frame shown of a sprite or a sheet
static int32_t inspected_level;         // the level shown of a texture's mipmaps
static bool field_active[FIELDS_COUNT];
static char field_text[FIELDS_COUNT][FIELD_TEXT_MAX];

// The rotation shown in degrees, and the quaternion it stands for: kept while that is the node's,
// as many angles make one rotation and those typed must stay.
static sr_fixed_t angles[3];
static sr_3d_quaternion_t angles_rotation;

// A colour as its picker has it, and the intensity multiplied into it: its largest part, or 1 if none
// is over. Kept until what it colours is changed other than by the picker, so that a darker colour
// picked for a bright light doesn't change its intensity.
typedef struct
{
    struct nk_colorf picked;
    sr_fixed_t intensity;
    sr_3d_color_t color;    // what the two stand for
} color_edit_t;
static color_edit_t light_color;
static color_edit_t material_colors[3];         // emissive, diffuse and specular

// The inspector's edits, oldest first, to undo and redo: those before undo_done are done, and the
// rest undone. The oldest makes way once there are UNDO_MAX.
typedef enum { EDIT_NODE, EDIT_LIGHT, EDIT_MATERIAL, EDIT_NODE_MATERIAL } edit_kind_t;     // the last is of a node's own copy
typedef union
{
    struct
    {
        sr_3d_placement_t placement;
        uint16_t frame;
        uint8_t fade;
        bool visible;
        bool pickable;
    } node;
    sr_3d_color_t light;
    sr_3d_material_t material;
} edit_value_t;
typedef struct
{
    edit_kind_t kind;
    sr_3d_world_node_handle_t node;     // the node selected, or SR_3D_WORLD_NODE_NONE once its world is gone
    void* object;                       // the light's colour or the material, or NULL for the node itself
    edit_value_t before;
    edit_value_t after;
} edit_t;
#define UNDO_MAX 128
static edit_t edits[UNDO_MAX];
static int32_t edits_count;
static int32_t undo_done;
static int32_t undo_steps;              // asked for since the last frame: back if negative, on if positive
static bool edit_open;                  // the last edit goes on: a button is held or its field typed in
static int32_t edit_field;              // the field it is typed in, or -1
static bool control_down;
static bool shift_down;

// The pointer: a drag of the world, by the button that started it, and how far it went since the
// last frame and in all. The left button picks a node as it goes down, and a finger that hardly
// moves, which might be about to drag, as it goes up.
enum { DRAG_NONE, DRAG_ORBIT, DRAG_PAN, DRAG_MOVE };       // the left button's moves the node, once it has a handle
static int32_t drag;
static enum nk_buttons drag_button;     // that started it: a finger's is the left
static int32_t drag_x, drag_y;
static int32_t drag_dx, drag_dy;
static int32_t drag_travel;
static bool double_down;                // NK_BUTTON_DOUBLE is down
static bool pick_pending;
static bool pick_double;                // by a double click, which frames what it picks
static int32_t pick_x, pick_y;
#define PICK_TRAVEL_MAX 4

// The windows' widths on the left and on the right, and the gaps round them, in pixels.
#define LEFT_WIDTH 200
#define RIGHT_WIDTH 300
#define WINDOW_GAP 8

// The height of a row and the width of the inspector's names, in pixels.
#define ROW_HEIGHT 18
#define ROW ((float)ROW_HEIGHT)
#define PROPERTY_NAME_WIDTH 72
#define TEXTURE_PICTURE_SIZE 96         // the longer side of a material's texture in the inspector

// The colour of the titles over the inspector's groups of properties.
#define GROUP_TITLE nk_rgb(150, 200, 255)

// The timeline's lines: their names' width, their height, and how many show before they scroll. And
// the height of the graph under them.
#define TRACK_NAME_WIDTH 88
#define TRACK_HEIGHT 16
#define TRACKS_SHOWN 5
#define GRAPH_HEIGHT 90

static int32_t clamp(int32_t value, int32_t min, int32_t max)
{
    return value < min ? min : value > max ? max : value;
}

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

// An asset's name, else its kind, its place in the pack's list and its texture's name.
static void placed_text(sr_assets_type_t type, const char* kind, const pack_list_t* list, const void* object, const sr_backbuffer_t* map, char* text, size_t size)
{
    const uint32_t id = asset_id(type, object);
    const uint32_t map_id = map != NULL ? asset_id(SR_ASSETS_TYPE_TEXTURE, map) : 0;
    const char* map_name = map_id != 0 ? sr_assets_name(assets, map_id) : NULL;
    uint32_t place = 0;
    while (place < list->count && list->items[place] != object) { ++place; }
    if (id != 0) { id_text(id, text, size); }
    else if (map_name != NULL) { snprintf(text, size, "%s %u, %s", kind, (unsigned)place, map_name); }
    else { snprintf(text, size, "%s %u", kind, (unsigned)place); }
}

static void material_text(const sr_3d_material_t* material, char* text, size_t size)
{
    placed_text(SR_ASSETS_TYPE_MATERIAL, "material", &pack_materials, material, material->diffuse_map, text, size);
}

static void sheet_text(const sr_sprite_sheet_t* sheet, char* text, size_t size)
{
    placed_text(SR_ASSETS_TYPE_SHEET, "sheet", &pack_sheets, sheet, sheet->image, text, size);
}

static void sprite_text(const sr_3d_sprite_t* sprite, char* text, size_t size)
{
    placed_text(SR_ASSETS_TYPE_SPRITE, "sprite", &pack_sprites, sprite, sprite->sheet->image, text, size);
}

static void texture_text(const sr_backbuffer_t* texture, char* text, size_t size)
{
    const uint32_t id = asset_id(SR_ASSETS_TYPE_TEXTURE, texture);
    if (id != 0) { id_text(id, text, size); } else { snprintf(text, size, "unnamed"); }
}

// A node as the hierarchy shows it: its name, else its mesh's and its index, as nodes can share a mesh,
// else its kind, its index and its id.
static void node_text(sr_3d_world_node_handle_t handle, char* text, size_t size)
{
    static const char* const kinds[] = { "group", "mesh", "sprite", "camera", "light", "particles" };
    const sr_3d_world_node_t* node = sr_3d_world_node(world, handle);
    const char* kind = node->kind <= SR_3D_NODE_KIND_PARTICLES ? kinds[node->kind] : "node";
    const uint32_t index = handle & 0xffffu;
    const char* name = node->id != 0 ? sr_assets_name(assets, node->id) : NULL;
    const uint32_t mesh = name == NULL && node->kind == SR_3D_NODE_KIND_MESH ? asset_id(SR_ASSETS_TYPE_MESH, node->object) : 0;
    const char* mesh_name = mesh != 0 ? sr_assets_name(assets, mesh) : NULL;
    if (name != NULL) { snprintf(text, size, "%s", name); }
    else if (mesh_name != NULL) { snprintf(text, size, "%s #%u", mesh_name, (unsigned)index); }
    else if (handle == world->root) { snprintf(text, size, "world"); }
    else if (handle == viewer_lights[0]) { snprintf(text, size, "viewer's light"); }
    else if (handle == viewer_lights[1]) { snprintf(text, size, "viewer's ambient light"); }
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

// When a clip's key frame is, in seconds from its start. A looping clip has one more, its end.
static sr_fixed_t key_time(const sr_3d_animation_clip_t* clip, uint32_t key)
{
    if (clip->frame_times != NULL) { return clip->frame_times[key]; }
    return SR_FIXED_DIV(SR_INT32_TO_FIXED((int32_t)key), clip->frames_per_second);
}

// The time to seek to for a key frame: key_time() can be rounded to just before it, where the pose still
// has the last one's values for what is held.
static sr_fixed_t key_seek_time(const sr_3d_animation_clip_t* clip, uint32_t key)
{
    const sr_fixed_t time = key_time(clip, key);
    sr_3d_pose_t pose;
    sr_3d_animation_pose(clip, time, &pose);
    return pose.frame == clip->first_frame + key ? time : time + 1;
}

// Makes a clip's pose a key frame's if it is within a step of time of it, as near as a time sought for
// the key frame can be: just after it, or just before the last of a clip that doesn't loop.
static void pose_at_key(const sr_3d_animation_clip_t* clip, sr_3d_pose_t* pose)
{
    if (clip->frame_times != NULL) { return; }
    const sr_fixed_t step = clip->frames_per_second / SR_FIXED_1;
    if (pose->blend >= SR_FIXED_1 - step) { pose->frame = pose->next_frame; }
    if (pose->blend <= step || pose->blend >= SR_FIXED_1 - step) { pose->blend = 0; }
}

// A clip's length in seconds, as the animator plays it.
static sr_fixed_t clip_duration(const sr_3d_animation_clip_t* clip)
{
    return key_time(clip, clip->loops ? clip->frames_count : clip->frames_count - 1u);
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

// Thousandths as a decimal number, without the zeros that end it: -12550 is -12.55.
static void decimal_text(int32_t thousandths, char* text, size_t size)
{
    const uint32_t magnitude = thousandths < 0 ? 0u - (uint32_t)thousandths : (uint32_t)thousandths;
    int length = snprintf(text, size, "%s%u.%03u", thousandths < 0 ? "-" : "", (unsigned)(magnitude / 1000), (unsigned)(magnitude % 1000));
    assert(length > 0 && (size_t)length < size);
    while (text[length - 1] == '0') { text[--length] = 0; }
    if (text[length - 1] == '.') { text[--length] = 0; }
}

// Reads a decimal number as thousandths, within limit either side of 0; further digits are dropped.
// Returns false if the text isn't a number.
static bool decimal_parse(const char* text, int32_t limit, int32_t* thousandths)
{
    const bool negative = *text == '-';
    if (negative) { ++text; }
    int64_t value = 0;
    int32_t decimals = -1;                  // digits after the point, or -1 before it
    bool any = false;
    for (; *text != 0; ++text)
    {
        if (*text == '.' && decimals < 0) { decimals = 0; continue; }
        if (*text < '0' || *text > '9') { return false; }
        any = true;
        if (decimals >= 3) { continue; }
        if (decimals >= 0) { ++decimals; }
        value = value * 10 + (*text - '0');
        if (value > INT32_MAX) { value = INT32_MAX; }
    }
    for (int32_t d = decimals < 0 ? 0 : decimals; d < 3; ++d) { value *= 10; }
    if (value > limit) { value = limit; }
    *thousandths = (int32_t)(negative ? -value : value);
    return any;
}

// The angle of the vector (x, y) in degrees, from -180 to 180, and its length times ANGLE_GAIN in
// 2.30: CORDIC, which turns the vector onto the x axis by ever smaller angles whose tangents are
// powers of 2, each turn lengthening it. x and y are 2.30, up to 2.
#define ANGLE_GAIN 1768195363               // 1.6467603, in 2.30
static sr_fixed_t angle_of(int64_t y, int64_t x, int64_t* length)
{
    // atan(2^-i) in degrees, 16.16.
    static const int32_t turns[] = { 2949120, 1740967, 919879, 466945, 234379, 117304, 58666, 29335, 14668, 7334, 3667, 1833, 917, 458, 229, 115, 57, 29, 14, 7 };
    int32_t angle = 0;
    if (x < 0)
    {
        angle = (y < 0 ? -180 : 180) * 65536;
        x = -x;
        y = -y;
    }
    for (size_t i = 0; i < sizeof(turns) / sizeof(*turns); ++i)
    {
        const int64_t scale = (int64_t)1 << i;
        const int64_t dx = y / scale;
        const int64_t dy = x / scale;
        if (y > 0) { x += dx; y -= dy; angle += turns[i]; }
        else { x -= dx; y += dy; angle -= turns[i]; }
    }
    if (length != NULL) { *length = x; }
    const int32_t to_fixed = 65536 / SR_FIXED_1;
    return (angle + (angle < 0 ? -to_fixed / 2 : to_fixed / 2)) / to_fixed;
}

// A rotation as degrees about z, then x, then y, x from -90 to 90.
static void rotation_to_angles(const sr_3d_quaternion_t* q, sr_fixed_t degrees[3])
{
    // The entries of its matrix that hold them, in 2.30.
    const int64_t x = q->x, y = q->y, z = q->z, w = q->w;
    const int64_t one = SR_3D_QUATERNION_ONE;
    const int64_t half = one / 2;
    const int64_t sin_x = (w * x - y * z) / half;
    int64_t cos_x;                          // times ANGLE_GAIN, so sin_x is too
    degrees[1] = angle_of((x * z + w * y) / half, one - (x * x + y * y) / half, &cos_x);
    degrees[2] = angle_of((x * y + w * z) / half, one - (x * x + z * z) / half, NULL);
    degrees[0] = angle_of(sin_x * ANGLE_GAIN / one, cos_x, NULL);
    if (cos_x < one / 2048)
    {
        // Straight up or down, where y and z turn about the same axis: all of it as y.
        degrees[1] = angle_of((w * y - x * z) / half, one - (y * y + z * z) / half, NULL);
        degrees[2] = 0;
    }
}

static void rotation_from_angles(sr_3d_quaternion_t* q, const sr_fixed_t degrees[3])
{
    sr_3d_quaternion_t about_x, about_z;
    sr_3d_quaternion_rotation(q, degrees[1], 0, SR_FIXED_1, 0);
    sr_3d_quaternion_rotation(&about_x, degrees[0], SR_FIXED_1, 0, 0);
    sr_3d_quaternion_rotation(&about_z, degrees[2], 0, 0, SR_FIXED_1);
    sr_3d_quaternion_multiply(q, q, &about_x);
    sr_3d_quaternion_multiply(q, q, &about_z);
}

// ---------------------------------------------------------------------------------------------
// The camera

// The box that a particle node's particles are born in and cross in their lives, in its space, with
// a sprite's size round it. What accelerates them is left out.
static void particles_box(const sr_3d_particles_emitter_t* emitter, sr_fixed_t* center, sr_fixed_t* extents)
{
    const sr_fixed_t* size = emitter->sprite->size;
    for (int32_t k = 0; k < 3; ++k)
    {
        const sr_fixed_t variation = emitter->position_variation[k];
        center[k] = SR_FIXED_MUL(emitter->velocity[k], emitter->lifetime) / 2;
        extents[k] = (center[k] < 0 ? -center[k] : center[k]) + (variation < 0 ? -variation : variation) + (size[0] > size[1] ? size[0] : size[1]) / 2;
    }
}

// The box, along the world's axes, round the meshes and sprites of a node and those under it, without
// what is hidden under it if visible_only. Returns false if there are none.
static bool node_bounds(sr_3d_world_node_handle_t within, bool visible_only, sr_fixed_t low[3], sr_fixed_t high[3])
{
    bool any = false;
    bool skip = false;
    for (int32_t k = 0; k < 3; ++k)
    {
        low[k] = SR_FIXED_MAX;
        high[k] = -SR_FIXED_MAX;
    }
    for (sr_3d_world_node_handle_t n = within; n != SR_3D_WORLD_NODE_NONE; n = sr_3d_world_node_next(world, within, n, skip))
    {
        const sr_3d_world_node_t* node = sr_3d_world_node(world, n);
        skip = visible_only && n != within && !node->visible;
        if (skip) { continue; }
        sr_fixed_t center[3] = { 0, 0, 0 };
        sr_fixed_t extents[3];
        if (node->kind == SR_3D_NODE_KIND_MESH)
        {
            const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)node->object;
            memcpy(center, mesh->positions_center, sizeof(center));
            memcpy(extents, mesh->positions_extents, sizeof(extents));
        }
        else if (node->kind == SR_3D_NODE_KIND_SPRITE)
        {
            // As wide every way, as it faces the camera wherever that is.
            const sr_3d_sprite_t* sprite = (const sr_3d_sprite_t*)node->object;
            const sr_fixed_t half = (sprite->size[0] > sprite->size[1] ? sprite->size[0] : sprite->size[1]) / 2;
            for (int32_t k = 0; k < 3; ++k) { extents[k] = half; }
            if (sprite->anchor == SR_3D_SPRITE_BOTTOM) { center[1] = sprite->size[1] / 2; }
        }
        else if (node->kind == SR_3D_NODE_KIND_PARTICLES) { particles_box(&sr_3d_world_node_particles(world, n)->emitter, center, extents); }
        else { continue; }
        sr_3d_transform_t transform;
        sr_3d_world_node_transform(world, n, &transform);
        for (int32_t corner = 0; corner < 8; ++corner)
        {
            sr_fixed_t point[3];
            sr_fixed_t placed[3];
            for (int32_t k = 0; k < 3; ++k) { point[k] = center[k] + ((corner >> k) & 1 ? extents[k] : -extents[k]); }
            sr_3d_transform_point(placed, &transform, point);
            for (int32_t k = 0; k < 3; ++k)
            {
                if (placed[k] < low[k]) { low[k] = placed[k]; }
                if (placed[k] > high[k]) { high[k] = placed[k]; }
            }
        }
        any = true;
    }
    return any;
}

// Points the orbit camera at the world's meshes and sprites from a little above and to the side.
static void frame_world(void)
{
    sr_fixed_t low[3], high[3];
    const bool any = node_bounds(world->root, false, low, high);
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
        if (radius < RADIUS_MIN) { radius = RADIUS_MIN; }
    }
    framed_radius = radius;
    distance = radius * 3;
    turn_ms = 0;
    yaw = YAW_START;
    pitch = PITCH_START;
}

// Moves the camera nearer (scale under 1) or further (over 1), within reach of what it frames.
static void zoom(sr_fixed_t scale)
{
    distance = SR_FIXED_MUL(distance, scale);
    if (distance < framed_radius / 8) { distance = framed_radius / 8; }
    if (distance > radius * 64) { distance = radius * 64; }
}

// The height that the orbit camera sees at its target.
static sr_fixed_t seen_height(void)
{
    return (sr_fixed_t)((int64_t)distance * SEEN_HEIGHT_THOUSANDTHS / 1000);
}

// The orbit camera's axes in the world: its right, its up, which it has looking straight down too, and
// its back, from its target to it.
static void orbit_axes(sr_fixed_t right[3], sr_fixed_t up[3], sr_fixed_t back[3])
{
    sr_fixed_t sin_yaw, cos_yaw, sin_pitch, cos_pitch;
    sr_maths_trig(yaw < 0 ? yaw + SR_FIXED_360 : yaw, &sin_yaw, &cos_yaw);
    sr_maths_trig(pitch < 0 ? pitch + SR_FIXED_360 : pitch, &sin_pitch, &cos_pitch);
    right[0] = cos_yaw;
    right[1] = 0;
    right[2] = -sin_yaw;
    up[0] = -SR_FIXED_MUL(sin_pitch, sin_yaw);
    up[1] = cos_pitch;
    up[2] = -SR_FIXED_MUL(sin_pitch, cos_yaw);
    back[0] = SR_FIXED_MUL(cos_pitch, sin_yaw);
    back[1] = sin_pitch;
    back[2] = SR_FIXED_MUL(cos_pitch, cos_yaw);
}

// Turns the orbit camera to look the way that the last draw's camera did, but upright.
static void look_as_drawn(void)
{
    const sr_3d_transform_t* view = &world->drawn_camera.transform;
    const int64_t to_unit = (1 << 30) / SR_FIXED_1;
    const int64_t x = view->m[0][2] * to_unit, y = view->m[1][2] * to_unit, z = view->m[2][2] * to_unit;
    int64_t level = 0;
    if (x != 0 || z != 0) { yaw = angle_of(x, z, &level); }
    pitch = angle_of(y, level * (1 << 30) / ANGLE_GAIN, NULL);
    if (pitch > PITCH_MAX) { pitch = PITCH_MAX; } else if (pitch < -PITCH_MAX) { pitch = -PITCH_MAX; }
    turn_ms = 0;
}

// Points the orbit camera at the selected node and those under it, from the way that the world is seen
// already, and as near as has them all between the windows at the sides. A node with nothing to see,
// such as a light, goes in the middle with the camera as far away as it was.
static void frame_selected(void)
{
    if (world == NULL || sr_3d_world_node(world, selected) == NULL) { return; }
    if (scene_camera && !orbit) { look_as_drawn(); }
    orbit = nk_true;
    sr_fixed_t low[3], high[3];
    if (!node_bounds(selected, true, low, high))
    {
        sr_3d_transform_t transform;
        sr_3d_world_node_transform(world, selected, &transform);
        memcpy(target, transform.t, sizeof(target));
        return;
    }

    // How far the box reaches from its middle along the camera's right, up and back.
    sr_fixed_t axes[3][3];
    orbit_axes(axes[0], axes[1], axes[2]);
    int64_t reach[3] = { 0, 0, 0 };
    framed_radius = RADIUS_MIN;
    for (int32_t k = 0; k < 3; ++k)
    {
        const sr_fixed_t half = high[k] / 2 - low[k] / 2;
        target[k] = low[k] / 2 + high[k] / 2;
        if (half > framed_radius) { framed_radius = half; }
        for (int32_t axis = 0; axis < 3; ++axis)
        {
            reach[axis] += (int64_t)(axes[axis][k] < 0 ? -axes[axis][k] : axes[axis][k]) * half / SR_FIXED_1;
        }
    }

    // Half the height to see at the box's nearest side: its own or, if it is wide, what makes the width
    // between the middle and the windows its own. Some for a box that is seen end on, and an eighth
    // more to have room round it.
    const int32_t width = display->backbuffer->width;
    const int32_t height = display->backbuffer->height;
    int32_t room = width / 2 - RIGHT_WIDTH - 2 * WINDOW_GAP;
    if (room < width / 8) { room = width / 8; }
    int64_t half_height = reach[0] * (height / 2) / room;
    if (half_height < reach[1]) { half_height = reach[1]; }
    if (half_height < reach[2] / 4) { half_height = reach[2] / 4; }
    if (half_height < RADIUS_MIN) { half_height = RADIUS_MIN; }
    half_height += half_height / 8;
    // The distance that sees that height, from the box's nearest side: without perspective, how near
    // that is makes no difference.
    const int64_t away = half_height * 2 * 1000 / SEEN_HEIGHT_THOUSANDTHS + (isometric ? 0 : reach[2]);
    const int64_t furthest = (int64_t)radius * 64;
    distance = (sr_fixed_t)(away < furthest ? away : furthest);
}

// The orbit camera on a sphere round its target, looking at it, for the backbuffer's size.
static void place_camera(const sr_backbuffer_t* backbuffer)
{
    camera.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    const sr_fixed_t aspect = SR_FIXED_DIV(camera.half_width, camera.half_height);
    sr_fixed_t back = distance;
    if (isometric)
    {
        // As high as perspective sees at the target, from far enough back to have it all in front.
        const sr_fixed_t high = seen_height();
        back += radius * 2;
        sr_3d_orthographic_init(&camera.projection, SR_FIXED_MUL(high, aspect), high, 0, back + radius * 4);
    }
    else
    {
        sr_fixed_t near = distance / 64;
        if (near < SR_FIXED_1 / 64) { near = SR_FIXED_1 / 64; }
        sr_3d_perspective_init(&camera.projection, FOVY, aspect, near, distance + radius * 4);
    }

    sr_fixed_t sin_yaw, cos_yaw, sin_pitch, cos_pitch;
    sr_maths_trig(yaw < 0 ? yaw + SR_FIXED_360 : yaw, &sin_yaw, &cos_yaw);
    sr_maths_trig(pitch < 0 ? pitch + SR_FIXED_360 : pitch, &sin_pitch, &cos_pitch);
    const sr_fixed_t level = SR_FIXED_MUL(back, cos_pitch);
    const sr_fixed_t eye[3] = {
        target[0] + SR_FIXED_MUL(level, sin_yaw),
        target[1] + SR_FIXED_MUL(back, sin_pitch),
        target[2] + SR_FIXED_MUL(level, cos_yaw),
    };
    // Its own up, which it has looking straight down too.
    const sr_fixed_t up[3] = { -SR_FIXED_MUL(sin_pitch, sin_yaw), cos_pitch, -SR_FIXED_MUL(sin_pitch, cos_yaw) };
    sr_3d_transform_look_at(&camera.transform, eye, target, up);
}

// Applies the frame's drag: a turn, once round for the backbuffer's width, or a move of the
// target that keeps what is under the pointer there.
static void apply_drag(const sr_backbuffer_t* backbuffer)
{
    if (drag == DRAG_ORBIT)
    {
        turn_ms = 0;
        yaw = (yaw - (sr_fixed_t)((int64_t)SR_INT32_TO_FIXED(drag_dx) * 360 / backbuffer->width)) % SR_FIXED_360;
        pitch += (sr_fixed_t)((int64_t)SR_INT32_TO_FIXED(drag_dy) * 360 / backbuffer->width);
        if (pitch > PITCH_MAX) { pitch = PITCH_MAX; } else if (pitch < -PITCH_MAX) { pitch = -PITCH_MAX; }
    }
    else if (drag == DRAG_PAN)
    {
        const sr_fixed_t pixel = seen_height() / backbuffer->height;    // at the target's distance
        sr_fixed_t right[3], up[3], back[3];
        orbit_axes(right, up, back);
        for (int32_t k = 0; k < 3; ++k)
        {
            target[k] += SR_FIXED_MUL(pixel, up[k] * drag_dy - right[k] * drag_dx);
        }
    }
    drag_dx = 0;
    drag_dy = 0;
}

// Goes on with a turn to one of the gizmo's views.
static void apply_turn(int32_t ms)
{
    if (turn_ms == 0) { return; }
    const int32_t step = ms < turn_ms ? ms : turn_ms;
    const sr_fixed_t step_yaw = (sr_fixed_t)((int64_t)turn_yaw * step / turn_ms);
    const sr_fixed_t step_pitch = (sr_fixed_t)((int64_t)turn_pitch * step / turn_ms);
    yaw = (yaw + step_yaw) % SR_FIXED_360;
    pitch += step_pitch;
    turn_yaw -= step_yaw;
    turn_pitch -= step_pitch;
    turn_ms -= step;
}

// ---------------------------------------------------------------------------------------------
// The outline

// Draws the depth of the meshes added since the last call into the outline's z-buffer.
static void outline_draw_meshes(void)
{
    if (outline_meshes_count == 0) { return; }
    sr_3d_prepare_meshes(outline_list, NULL, outline_z_buffer, &world->drawn_camera, NULL, outline_meshes, outline_meshes_count, .run = display->run);
    sr_3d_draw_triangle_list(outline_list, NULL, .run = display->run);
    outline_meshes_count = 0;
}

// Adds submeshes of a mesh node's mesh, a bit each, to those that outline_draw_meshes() draws: with
// a material in place of their own, which is copied, or NULL.
static void outline_add(const sr_3d_world_node_t* node, uint32_t submeshes, const sr_3d_material_t* material)
{
    if (outline_meshes_count == OUTLINE_MESHES_MAX) { outline_draw_meshes(); }
    const uint32_t index = outline_meshes_count++;
    sr_3d_mesh_instance_t* instance = &outline_meshes[index];
    memset(instance, 0, sizeof(*instance));
    instance->mesh = (const sr_3d_mesh_t*)node->object;
    instance->model = node->world;
    if (instance->mesh->skin != NULL) { instance->pose = node->pose; }
    instance->submeshes = submeshes;
    if (material != NULL)
    {
        outline_materials[index] = *material;
        instance->material = &outline_materials[index];
    }
}

// The material that a mesh node draws a submesh with: its own copy, as one that an animation changes
// has, or its mesh's. NULL if the submesh has none.
static const sr_3d_material_t* drawn_material(sr_3d_world_node_handle_t handle, uint32_t submesh)
{
    const sr_3d_material_t* own = sr_3d_world_node_material(world, handle, submesh);
    return own != NULL ? own : ((const sr_3d_mesh_t*)sr_3d_world_node(world, handle)->object)->submeshes[submesh].material;
}

// Adds a mesh node's mesh. Each submesh has its material's culling and what its texture cuts out,
// but writes depth even if the material doesn't or is invisible: such a one, or one whose material is
// the node's own copy, is added by itself with a material that does, and the others together, so that
// their vertices are transformed once.
static void outline_mesh(sr_3d_world_node_handle_t handle)
{
    const sr_3d_world_node_t* node = sr_3d_world_node(world, handle);
    const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)node->object;
    uint32_t together = 0;
    for (uint32_t i = 0; i < mesh->submeshes_count; ++i)
    {
        const sr_3d_material_t* drawn = drawn_material(handle, i);
        if (drawn == NULL) { continue; }
        if (drawn == mesh->submeshes[i].material && drawn->compositing == 0 && drawn->transparency == 0)
        {
            together |= 1u << i;
            continue;
        }
        sr_3d_material_t material = *drawn;
        material.compositing = SR_3D_COLOR_WRITE_OFF;
        outline_add(node, 1u << i, &material);
    }
    if (together != 0) { outline_add(node, together, NULL); }
}

// Draws the depth of the selected node and those under it that show, as the last draw of the world
// placed them. Returns false if there is nothing to outline.
static bool outline_selected(void)
{
    if (world == NULL || sr_3d_world_node(world, selected) == NULL) { return false; }
    for (sr_3d_world_node_handle_t n = selected; n != SR_3D_WORLD_NODE_NONE; n = sr_3d_world_node(world, n)->parent)
    {
        if (!sr_3d_world_node(world, n)->visible) { return false; }
    }
    sr_3d_z_buffer_clear(outline_z_buffer);
    bool drawn = false;
    bool visible = true;
    for (sr_3d_world_node_handle_t n = selected; n != SR_3D_WORLD_NODE_NONE; n = sr_3d_world_node_next(world, selected, n, !visible))
    {
        const sr_3d_world_node_t* node = sr_3d_world_node(world, n);
        visible = node->visible;
        if (!visible) { continue; }
        if (node->kind == SR_3D_NODE_KIND_MESH) { outline_mesh(n); }
        else if (node->kind == SR_3D_NODE_KIND_SPRITE)
        {
            sr_3d_sprite_t sprite = *(const sr_3d_sprite_t*)node->object;
            sprite.compositing = 0;
            sr_3d_sprite_instance_t instance;
            sr_3d_world_node_sprite_instance(world, n, &instance);
            instance.sprite = &sprite;
            sr_3d_draw_sprites(NULL, outline_z_buffer, &world->drawn_camera, &instance, 1);
        }
        else { continue; }
        drawn = true;
    }
    outline_draw_meshes();
    return drawn;
}

// The words in a row of the outline's bits, with the one on either side.
static int32_t outline_stride(int32_t width)
{
    return (width + 31) / 32 + 2;
}

// The rows are shared between the threads in OUTLINE_JOBS runs, each of which finds the first and
// last of its rows that the selection covers any of: none if the last is before the first.
#define OUTLINE_JOBS 16
typedef struct
{
    int32_t width;
    int32_t height;
    int32_t first_row[OUTLINE_JOBS];
    int32_t last_row[OUTLINE_JOBS];
} outline_cover_t;

// Sets the outline's bits from its depths in one run of rows: a job for sr_run_parallel_t.
static void outline_cover(void* data, uint32_t index)
{
    outline_cover_t* cover = (outline_cover_t*)data;
    const int32_t width = cover->width;
    const int32_t stride = outline_stride(width);
    const int32_t words = stride - 2;
    const int32_t top = cover->height * (int32_t)index / OUTLINE_JOBS;
    const int32_t bottom = cover->height * ((int32_t)index + 1) / OUTLINE_JOBS;
    int32_t first_row = cover->height;
    int32_t last_row = -1;
    const sr_3d_depth_t* depths = outline_depths + (size_t)width * (size_t)top;
    for (int32_t y = top; y < bottom; ++y)
    {
        uint32_t* covered = outline + (y + OUTLINE_WIDTH) * stride + 1;
        uint32_t any = 0;
        for (int32_t w = 0; w < words; ++w)
        {
            const int32_t count = w < words - 1 ? 32 : width - 32 * w;
            uint32_t bits = 0;
            uint32_t written = 0;           // 0 only if they all are, which is far: most words, and quick to find
            for (int32_t i = 0; i < count; ++i) { written |= depths[i]; }
            if (written != 0)
            {
                for (int32_t i = 0; i < count; ++i) { bits |= (uint32_t)(depths[i] != 0) << i; }
            }
            covered[w] = bits;
            any |= bits;
            depths += count;
        }
        if (any == 0) { continue; }
        if (first_row > y) { first_row = y; }
        last_row = y;
    }
    cover->first_row[index] = first_row;
    cover->last_row[index] = last_row;
}

// Outlines what is selected: colours the pixels that it doesn't cover within OUTLINE_WIDTH of one
// that it does, a disc about each. So the line is as wide whatever its shape and distance, which a
// larger copy of the mesh behind it wouldn't give one that isn't convex and round its origin.
static void draw_outline(sr_backbuffer_t* backbuffer)
{
    if (!outline_selected()) { return; }
    const int32_t width = backbuffer->width;
    const int32_t height = backbuffer->height;
    const int32_t stride = outline_stride(width);
    const int32_t words = stride - 2;
    sr_3d_z_buffer_read(outline_z_buffer, 0, 0, width, height, outline_depths);
    outline_cover_t cover = { .width = width, .height = height };
    const sr_run_parallel_t run = display->run != NULL ? display->run : &sr_run_serial;
    run(&outline_cover, &cover, OUTLINE_JOBS);
    int32_t first_row = height;
    int32_t last_row = -1;
    for (int32_t i = 0; i < OUTLINE_JOBS; ++i)
    {
        if (first_row > cover.first_row[i]) { first_row = cover.first_row[i]; }
        if (last_row < cover.last_row[i]) { last_row = cover.last_row[i]; }
    }
    if (last_row < 0) { return; }
    first_row = first_row > OUTLINE_WIDTH ? first_row - OUTLINE_WIDTH : 0;
    last_row = last_row + OUTLINE_WIDTH < height ? last_row + OUTLINE_WIDTH : height - 1;

    const sr_pixel_t color = OUTLINE_COLOR;
    const uint16_t clip = sr_scissor_check_rect(backbuffer, 0, (int16_t)first_row, (int16_t)width, (int16_t)(last_row - first_row + 1));
    const uint32_t last_word = UINT32_MAX >> (32 * words - width);
    for (int32_t y = first_row; y <= last_row; ++y)
    {
        // The disc is 2 pixels either side in the row and those next to it, and 1 in the rows 2 away.
        const uint32_t* covered = outline + (y + OUTLINE_WIDTH) * stride + 1;
        #define OUTLINE_WITHIN_1(w) (covered[(w) - stride] | covered[w] | covered[(w) + stride])
        #define OUTLINE_WITHIN_2(w) (OUTLINE_WITHIN_1(w) | covered[(w) - 2 * stride] | covered[(w) + 2 * stride])
        int32_t start = -1;                 // of the run of the outline's pixels that x is in, or -1
        uint32_t previous = 0;              // whether the last word's last pixel is in the outline
        for (int32_t w = 0; w < words; ++w)
        {
            const uint32_t near_rows = OUTLINE_WITHIN_1(w);
            const uint32_t all_rows = OUTLINE_WITHIN_2(w);
            uint32_t on = all_rows | all_rows << 1 | all_rows >> 1 | near_rows << 2 | near_rows >> 2;
            on |= OUTLINE_WITHIN_2(w - 1) >> 31 | OUTLINE_WITHIN_2(w + 1) << 31;
            on |= OUTLINE_WITHIN_1(w - 1) >> 30 | OUTLINE_WITHIN_1(w + 1) << 30;
            on &= ~covered[w];
            if (w == words - 1) { on &= last_word; }

            // The bits that differ from the one before, where runs start and end.
            for (uint32_t edges = on ^ (on << 1 | previous); edges != 0; edges &= edges - 1)
            {
                const int32_t x = 32 * w + (int32_t)SR_CTZ32(edges);
                if (start < 0) { start = x; }
                else
                {
                    sr_draw_line_horizontal(backbuffer, clip, (int16_t)start, (int16_t)y, (int16_t)(x - 1), color);
                    start = -1;
                }
            }
            previous = on >> 31;
        }
        if (start >= 0) { sr_draw_line_horizontal(backbuffer, clip, (int16_t)start, (int16_t)y, (int16_t)(width - 1), color); }
        #undef OUTLINE_WITHIN_1
        #undef OUTLINE_WITHIN_2
    }
}

// ---------------------------------------------------------------------------------------------
// The gizmos

// A mesh round its z axis: rings of LATHE_SIDES corners or fewer, each ring joined to the next.
#define LATHE_SIDES 12
#define LATHE_RINGS 5
typedef struct
{
    int16_t z;
    int16_t radius;
} lathe_ring_t;                         // of 1, as a mesh's positions are
typedef struct
{
    int16_t positions[LATHE_RINGS * LATHE_SIDES * 3];
    uint16_t strips[(LATHE_RINGS - 1) * (LATHE_SIDES + 1) * 2];
    uint16_t strip_lengths[LATHE_RINGS - 1];
    sr_3d_submesh_t submesh;
    sr_3d_mesh_t mesh;
} lathe_t;
static lathe_t gizmo_arrow;             // from its origin to z = 1
static lathe_t gizmo_cone;              // its tip towards its origin
static lathe_t gizmo_cube;
static lathe_t gizmo_plane;             // a square from its origin along x and y, PLANE_LENGTH of 1

#define LATHE_UNITS(v) ((int16_t)((v) * 32767.0f))
static const lathe_ring_t arrow_rings[] = { { 0, 0 }, { 0, LATHE_UNITS(0.018f) }, { LATHE_UNITS(0.75f), LATHE_UNITS(0.018f) },
    { LATHE_UNITS(0.75f), LATHE_UNITS(0.08f) }, { LATHE_UNITS(1.0f), 0 } };
static const lathe_ring_t cone_rings[] = { { LATHE_UNITS(0.26f), 0 }, { LATHE_UNITS(0.9f), LATHE_UNITS(0.27f) }, { LATHE_UNITS(0.9f), 0 } };
static const lathe_ring_t cube_rings[] = { { LATHE_UNITS(-0.2f), 0 }, { LATHE_UNITS(-0.2f), LATHE_UNITS(0.283f) },
    { LATHE_UNITS(0.2f), LATHE_UNITS(0.283f) }, { LATHE_UNITS(0.2f), 0 } };

// The gizmos' materials: the axes', the other way along each, the cube's, what the pointer is over, and
// the planes across each axis.
enum { GIZMO_MATERIAL_BACK = 3, GIZMO_MATERIAL_CUBE = 4, GIZMO_MATERIAL_HOVERED = 5, GIZMO_MATERIAL_PLANE = 6, GIZMO_MATERIALS_COUNT = 9 };
#define GIZMO_MATERIAL(r, g, b, ...) { .emissive = { SR_FLOAT_TO_FIXED(0.5f * (r)), SR_FLOAT_TO_FIXED(0.5f * (g)), SR_FLOAT_TO_FIXED(0.5f * (b)) }, \
    .diffuse = { SR_FLOAT_TO_FIXED(0.6f * (r)), SR_FLOAT_TO_FIXED(0.6f * (g)), SR_FLOAT_TO_FIXED(0.6f * (b)) }, \
    .shading = SR_3D_SHADE_FLAT, .culling = SR_3D_CULL_NONE, __VA_ARGS__ }
#define GIZMO_PLANE_MATERIAL(r, g, b) GIZMO_MATERIAL(r, g, b, .transparency = SR_FLOAT_TO_FIXED(0.45f), .compositing = SR_3D_DEPTH_WRITE_OFF)
static const sr_3d_material_t gizmo_materials[GIZMO_MATERIALS_COUNT] = {
    GIZMO_MATERIAL(0.95f, 0.25f, 0.15f, .layer = 0), GIZMO_MATERIAL(0.45f, 0.9f, 0.1f, .layer = 0), GIZMO_MATERIAL(0.2f, 0.45f, 1.0f, .layer = 0),
    GIZMO_MATERIAL(0.7f, 0.7f, 0.7f, .layer = 0), GIZMO_MATERIAL(0.9f, 0.9f, 0.9f, .layer = 0), GIZMO_MATERIAL(1.0f, 0.85f, 0.2f, .layer = 0),
    GIZMO_PLANE_MATERIAL(0.95f, 0.25f, 0.15f), GIZMO_PLANE_MATERIAL(0.45f, 0.9f, 0.1f), GIZMO_PLANE_MATERIAL(0.2f, 0.45f, 1.0f),
};

// The camera's gizmo: a cone for each end of the axes, x, y, z then -x, -y, -z, and the cube.
enum { GIZMO_NONE = -1, GIZMO_CUBE = 6 };
#define GIZMO_RADIUS 40                 // from its middle to the cones' ends, in pixels
#define GIZMO_MARGIN 58                 // room for it and the axes' letters
#define ARROW_LENGTH 64                 // the origin's arrows', in pixels
#define PLANE_LENGTH 20                 // its squares' sides, in pixels

// The origin's handles: the arrows along x, y and z, then the squares across each. And the one that is
// dragged, or GIZMO_NONE.
#define HANDLE_PLANE 3
#define HANDLES_COUNT 6
static int32_t move_handle = -1;
#define GIZMO_UNIT 32                   // the pixels in a unit of what the gizmos are drawn in

static void lathe_init(lathe_t* lathe, const lathe_ring_t* rings, int32_t rings_count, int32_t sides)
{
    assert(rings_count <= LATHE_RINGS && sides <= LATHE_SIDES);
    for (int32_t i = 0; i < sides; ++i)
    {
        sr_fixed_t sina, cosa;
        sr_maths_trig(SR_INT32_TO_FIXED(360 * i + 180) / sides, &sina, &cosa);
        for (int32_t r = 0; r < rings_count; ++r)
        {
            int16_t* position = &lathe->positions[(r * sides + i) * 3];
            position[0] = (int16_t)(rings[r].radius * cosa / SR_FIXED_1);
            position[1] = (int16_t)(rings[r].radius * sina / SR_FIXED_1);
            position[2] = rings[r].z;
        }
    }
    uint16_t* strip = lathe->strips;
    for (int32_t r = 0; r < rings_count - 1; ++r)
    {
        for (int32_t i = 0; i <= sides; ++i)
        {
            *strip++ = (uint16_t)(r * sides + i % sides);
            *strip++ = (uint16_t)((r + 1) * sides + i % sides);
        }
        lathe->strip_lengths[r] = (uint16_t)((sides + 1) * 2);
    }
    lathe->submesh = (sr_3d_submesh_t){ .strips = lathe->strips, .strips_count = (uint16_t)(strip - lathe->strips),
        .strip_lengths = lathe->strip_lengths, .strip_lengths_count = (uint16_t)(rings_count - 1), .material = &gizmo_materials[GIZMO_MATERIAL_CUBE] };
    lathe->mesh = (sr_3d_mesh_t){ .positions = lathe->positions, .vertices_count = (uint16_t)(rings_count * sides),
        .submeshes = &lathe->submesh, .submeshes_count = 1, .color = { 255, 255, 255 } };
    sr_3d_mesh_compute_extents(&lathe->mesh);
}

static void init_gizmos(void)
{
    lathe_init(&gizmo_arrow, arrow_rings, 5, LATHE_SIDES);
    lathe_init(&gizmo_cone, cone_rings, 3, LATHE_SIDES);
    lathe_init(&gizmo_cube, cube_rings, 4, 4);

    // The square is a lathe's mesh with one strip, its corners put in place.
    static const lathe_ring_t ends[] = { { 0, 0 }, { 0, 0 } };
    lathe_init(&gizmo_plane, ends, 2, 2);
    for (int32_t i = 0; i < 4; ++i)
    {
        gizmo_plane.positions[i * 3] = (int16_t)(i & 1 ? 32767 * PLANE_LENGTH / ARROW_LENGTH : 0);
        gizmo_plane.positions[i * 3 + 1] = (int16_t)(i & 2 ? 32767 * PLANE_LENGTH / ARROW_LENGTH : 0);
        gizmo_plane.strips[i] = (uint16_t)i;
    }
    gizmo_plane.strip_lengths[0] = 4;
    gizmo_plane.submesh.strips_count = 4;
    sr_3d_mesh_compute_extents(&gizmo_plane.mesh);
}

// Draws one of the gizmos' meshes with its origin at a pixel, its z axis along an axis of three in
// view space, or against it, and a size in pixels. The camera has no perspective and sees GIZMO_UNIT
// pixels a unit, so the size is the same wherever it is.
static void draw_gizmo_mesh(sr_backbuffer_t* backbuffer, const lathe_t* lathe, int32_t material, int32_t x, int32_t y, int32_t size,
    sr_fixed_t axes[3][3], int32_t axis, bool against)
{
    sr_3d_camera_t view;
    sr_3d_transform_identity(&view.transform);
    view.transform.t[2] = SR_INT32_TO_FIXED(8);
    view.half_width = SR_INT32_TO_FIXED(backbuffer->width) / 2;
    view.half_height = SR_INT32_TO_FIXED(backbuffer->height) / 2;
    sr_3d_orthographic_init(&view.projection, SR_INT32_TO_FIXED(backbuffer->width) / GIZMO_UNIT, SR_INT32_TO_FIXED(backbuffer->height) / GIZMO_UNIT,
        0, SR_INT32_TO_FIXED(16));

    // From above, to the right of the viewer.
    sr_3d_lighting_t lighting = { 0 };
    sr_3d_transform_identity(&lighting.lights[0].transform);
    lighting.lights[0].transform.m[0][2] = SR_FLOAT_TO_FIXED(0.3f);
    lighting.lights[0].transform.m[1][2] = SR_FLOAT_TO_FIXED(0.5f);
    lighting.lights[0].transform.m[2][2] = SR_FLOAT_TO_FIXED(0.81f);
    lighting.lights[0].color = (sr_3d_color_t){ SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 };

    sr_3d_transform_t model;
    for (int32_t row = 0; row < 3; ++row)
    {
        for (int32_t column = 0; column < 3; ++column)
        {
            const sr_fixed_t part = axes[(axis + column + 1) % 3][row] * size / GIZMO_UNIT;
            model.m[row][column] = against ? -part : part;
        }
    }
    model.t[0] = SR_INT32_TO_FIXED(2 * x - backbuffer->width) / (2 * GIZMO_UNIT);
    model.t[1] = SR_INT32_TO_FIXED(backbuffer->height - 2 * y) / (2 * GIZMO_UNIT);
    model.t[2] = 0;
    sr_3d_draw_mesh(backbuffer, outline_z_buffer, &view, &lighting, &lathe->mesh, NULL, &model, .material = &gizmo_materials[material]);
}

// An axis of the world in the view space of the camera last drawn through.
static void axis_in_view(const sr_fixed_t axis[3], sr_fixed_t in_view[3])
{
    const sr_3d_transform_t* view = &world->drawn_camera.transform;
    for (int32_t k = 0; k < 3; ++k)
    {
        in_view[k] = SR_FIXED_MUL(view->m[0][k], axis[0]) + SR_FIXED_MUL(view->m[1][k], axis[1]) + SR_FIXED_MUL(view->m[2][k], axis[2]);
    }
}

static sr_fixed_t dot(const sr_fixed_t a[3], const sr_fixed_t b[3])
{
    return (sr_fixed_t)(((int64_t)a[0] * b[0] + (int64_t)a[1] * b[1] + (int64_t)a[2] * b[2]) / SR_FIXED_1);
}

// Makes a vector's length 1, or returns false if it is 0. Its largest part is made 1 first, as it may
// be too small or too large to square.
static bool normalize(sr_fixed_t v[3])
{
    sr_fixed_t largest = 0;
    for (int32_t k = 0; k < 3; ++k)
    {
        const sr_fixed_t part = v[k] < 0 ? -v[k] : v[k];
        if (part > largest) { largest = part; }
    }
    if (largest == 0) { return false; }
    for (int32_t k = 0; k < 3; ++k) { v[k] = SR_FIXED_DIV(v[k], largest); }
    const sr_fixed_t scale = sr_maths_reciprocal_sqrt(dot(v, v));
    for (int32_t k = 0; k < 3; ++k) { v[k] = SR_FIXED_MUL(v[k], scale); }
    return true;
}

// Where the selected node's origin is on the screen, and its own axes in view space, a row each, as
// they look from there: with perspective one that isn't in the middle is seen at a slant, which is put
// into them. Returns false if there is none, or it is behind the camera or far off the edges.
static bool origin_place(int32_t* screen_x, int32_t* screen_y, sr_fixed_t axes[3][3])
{
    if (world == NULL || sr_3d_world_node(world, selected) == NULL) { return false; }
    sr_3d_transform_t transform;
    sr_3d_world_node_transform(world, selected, &transform);
    const sr_3d_camera_t* view = &world->drawn_camera;
    sr_fixed_t from_eye[3];
    for (int32_t k = 0; k < 3; ++k) { from_eye[k] = transform.t[k] - view->transform.t[k]; }
    sr_fixed_t origin[3];
    axis_in_view(from_eye, origin);
    const bool perspective = view->projection.type == SR_3D_PROJECTION_PERSPECTIVE;
    int64_t x, y;                       // in halves of the viewport, from its middle
    if (perspective)
    {
        if (-origin[2] < view->projection.near) { return false; }
        x = (int64_t)view->projection.x_scale * origin[0] / -origin[2];
        y = (int64_t)view->projection.y_scale * origin[1] / -origin[2];
    }
    else
    {
        x = (int64_t)origin[0] * SR_FIXED_1 / view->projection.x_scale;
        y = (int64_t)origin[1] * SR_FIXED_1 / view->projection.y_scale;
    }
    if (x < -2 * SR_FIXED_1 || x > 2 * SR_FIXED_1 || y < -2 * SR_FIXED_1 || y > 2 * SR_FIXED_1) { return false; }
    const int32_t width = display->backbuffer->width;
    const int32_t height = display->backbuffer->height;
    *screen_x = width / 2 + (int32_t)(x * width / 2 / SR_FIXED_1);
    *screen_y = height / 2 - (int32_t)(y * height / 2 / SR_FIXED_1);

    for (int32_t axis = 0; axis < 3; ++axis)
    {
        sr_fixed_t direction[3] = { transform.m[0][axis], transform.m[1][axis], transform.m[2][axis] };
        if (!normalize(direction)) { return false; }
        axis_in_view(direction, axes[axis]);
        for (int32_t k = 0; perspective && k < 2; ++k)
        {
            axes[axis][k] += (sr_fixed_t)((int64_t)origin[k] * axes[axis][2] / -origin[2]);
        }
    }
    return true;
}

// Turns the axes that point away from the viewer round, for the squares to be on the near side.
static void axes_towards_viewer(sr_fixed_t axes[3][3])
{
    for (int32_t axis = 0; axis < 3; ++axis)
    {
        if (axes[axis][2] >= 0) { continue; }
        for (int32_t k = 0; k < 3; ++k) { axes[axis][k] = -axes[axis][k]; }
    }
}

// Whether the square across an axis is seen so nearly from its edge that it is left out.
static bool plane_edge_on(sr_fixed_t axes[3][3], int32_t axis)
{
    // Twice its area on the screen, of 1, whichever way it goes round.
    const sr_fixed_t* u = axes[(axis + 1) % 3];
    const sr_fixed_t* v = axes[(axis + 2) % 3];
    const sr_fixed_t area = SR_FIXED_MUL(u[0], v[1]) - SR_FIXED_MUL(u[1], v[0]);
    return area < SR_FLOAT_TO_FIXED(0.15f) && area > -SR_FLOAT_TO_FIXED(0.15f);
}

// Whether an axis points so nearly at or from the viewer that its cones would be over the gizmo's cube,
// where they are neither drawn nor hit, or its arrow can't be dragged.
static bool gizmo_end_on(const sr_fixed_t axis[3])
{
    return SR_FIXED_MUL(axis[0], axis[0]) + SR_FIXED_MUL(axis[1], axis[1]) < SR_FLOAT_TO_FIXED(0.09f);
}

// The selected node's handle at a point of the last frame, or GIZMO_NONE: an arrow's tip, else a square.
static int32_t origin_hit(int32_t x, int32_t y)
{
    int32_t origin_x, origin_y;
    sr_fixed_t axes[3][3];
    if (!origin_place(&origin_x, &origin_y, axes)) { return GIZMO_NONE; }
    const int32_t dx = x - origin_x;
    const int32_t dy = origin_y - y;    // up, as the axes' y
    int32_t hit = GIZMO_NONE;
    int32_t nearest = 9 * 9 + 1;
    for (int32_t axis = 0; axis < 3; ++axis)
    {
        if (gizmo_end_on(axes[axis])) { continue; }
        const int32_t off_x = dx - axes[axis][0] * (ARROW_LENGTH * 7 / 8) / SR_FIXED_1;
        const int32_t off_y = dy - axes[axis][1] * (ARROW_LENGTH * 7 / 8) / SR_FIXED_1;
        if (off_x * off_x + off_y * off_y < nearest)
        {
            hit = axis;
            nearest = off_x * off_x + off_y * off_y;
        }
    }
    if (hit != GIZMO_NONE) { return hit; }

    axes_towards_viewer(axes);
    for (int32_t axis = 0; axis < 3; ++axis)
    {
        if (plane_edge_on(axes, axis)) { continue; }
        // How far along each side, of SR_FIXED_1 for a side ARROW_LENGTH long: within the square's?
        const sr_fixed_t* u = axes[(axis + 1) % 3];
        const sr_fixed_t* v = axes[(axis + 2) % 3];
        const int64_t area = ((int64_t)u[0] * v[1] - (int64_t)u[1] * v[0]) / SR_FIXED_1;
        const int64_t along_u = ((int64_t)dx * v[1] - (int64_t)dy * v[0]) * SR_FIXED_1 / area;
        const int64_t along_v = ((int64_t)dy * u[0] - (int64_t)dx * u[1]) * SR_FIXED_1 / area;
        const int64_t side = SR_INT32_TO_FIXED(PLANE_LENGTH);
        if (along_u >= 0 && along_u <= side && along_v >= 0 && along_v <= side) { return HANDLE_PLANE + axis; }
    }
    return GIZMO_NONE;
}

// Draws the selected node's handles at its origin: arrows along its own axes, and squares between them.
static void draw_origin_gizmo(sr_backbuffer_t* backbuffer)
{
    int32_t x, y;
    sr_fixed_t axes[3][3];
    if (!origin_place(&x, &y, axes)) { return; }
    int32_t lit = drag == DRAG_MOVE ? move_handle : GIZMO_NONE;
    if (drag == DRAG_NONE && !nk_window_is_any_hovered(&nk)) { lit = origin_hit((int32_t)nk.input.mouse.pos.x, (int32_t)nk.input.mouse.pos.y); }

    // The squares first, as what is behind them shows through.
    sr_fixed_t near_axes[3][3];
    memcpy(near_axes, axes, sizeof(near_axes));
    axes_towards_viewer(near_axes);
    for (int32_t axis = 0; axis < 3; ++axis)
    {
        const int32_t handle = HANDLE_PLANE + axis;
        if (plane_edge_on(near_axes, axis) && handle != lit) { continue; }
        draw_gizmo_mesh(backbuffer, &gizmo_plane, handle == lit ? GIZMO_MATERIAL_HOVERED : GIZMO_MATERIAL_PLANE + axis, x, y, ARROW_LENGTH, near_axes, axis, false);
    }
    for (int32_t axis = 0; axis < 3; ++axis)
    {
        draw_gizmo_mesh(backbuffer, &gizmo_arrow, axis == lit ? GIZMO_MATERIAL_HOVERED : axis, x, y, ARROW_LENGTH, axes, axis, false);
    }
}

// Where the camera's gizmo is: beside the inspector's place. Returns false if there is no room
// between the windows, or nothing to look at.
static bool gizmo_place(int32_t* x, int32_t* y)
{
    *x = display->backbuffer->width - RIGHT_WIDTH - 2 * WINDOW_GAP - GIZMO_MARGIN;
    *y = WINDOW_GAP + GIZMO_MARGIN;
    return world != NULL && *x - GIZMO_MARGIN > LEFT_WIDTH + 2 * WINDOW_GAP;
}

// The world's axes in view space, a row each: those of the camera last drawn through.
static void gizmo_axes(sr_fixed_t axes[3][3])
{
    memcpy(axes, world->drawn_camera.transform.m, sizeof(world->drawn_camera.transform.m));
}

// The part of the camera's gizmo at a point of the last frame, or GIZMO_NONE: the cube or the words
// under it, or else the nearest cone.
static int32_t gizmo_hit(int32_t x, int32_t y)
{
    int32_t middle_x, middle_y;
    if (!gizmo_place(&middle_x, &middle_y)) { return GIZMO_NONE; }
    const int32_t dx = x - middle_x;
    const int32_t dy = y - middle_y;
    if (dx * dx + dy * dy <= 10 * 10) { return GIZMO_CUBE; }
    if (dy > GIZMO_MARGIN && dy <= GIZMO_MARGIN + ROW_HEIGHT && dx >= -GIZMO_RADIUS && dx <= GIZMO_RADIUS) { return GIZMO_CUBE; }
    sr_fixed_t axes[3][3];
    gizmo_axes(axes);
    int32_t hit = GIZMO_NONE;
    sr_fixed_t nearest = 0;
    for (int32_t part = 0; part < 6; ++part)
    {
        const sr_fixed_t* axis = axes[part % 3];
        if (gizmo_end_on(axis)) { continue; }
        // The cone's end on the screen, and how far along to it, in 64ths, is nearest to the point.
        const int32_t end_x = (part < 3 ? axis[0] : -axis[0]) * GIZMO_RADIUS / SR_FIXED_1;
        const int32_t end_y = (part < 3 ? -axis[1] : axis[1]) * GIZMO_RADIUS / SR_FIXED_1;
        const int32_t along = clamp((dx * end_x + dy * end_y) * 64 / (end_x * end_x + end_y * end_y), 20, 60);
        const int32_t off_x = dx - end_x * along / 64;
        const int32_t off_y = dy - end_y * along / 64;
        const sr_fixed_t towards = part < 3 ? axis[2] : -axis[2];
        if (off_x * off_x + off_y * off_y <= 10 * 10 && (hit == GIZMO_NONE || towards > nearest))
        {
            hit = part;
            nearest = towards;
        }
    }
    return hit;
}

// Does what a click on a part of the camera's gizmo does.
static void gizmo_click(int32_t part)
{
    orbit = nk_true;
    if (part == GIZMO_CUBE)
    {
        isometric = !isometric;
        return;
    }
    // Looking straight down or up, the nearest quarter turn.
    const sr_fixed_t quarter = SR_INT32_TO_FIXED(90);
    const sr_fixed_t nearest = (yaw + (yaw < 0 ? -quarter / 2 : quarter / 2)) / quarter * quarter;
    const sr_fixed_t yaws[6] = { quarter, nearest, 0, -quarter, nearest, 2 * quarter };
    turn_yaw = (yaws[part] - yaw) % SR_FIXED_360;
    if (turn_yaw > SR_FIXED_360 / 2) { turn_yaw -= SR_FIXED_360; } else if (turn_yaw < -SR_FIXED_360 / 2) { turn_yaw += SR_FIXED_360; }
    turn_pitch = (part == 1 ? quarter : part == 4 ? -quarter : 0) - pitch;
    turn_ms = TURN_MS;
}

// What the camera looks from, if it is one of the gizmo's views: the front is -z, which models face.
static const char* view_name(void)
{
    static const char* const sides[4] = { "back", "right", "front", "left" };
    const sr_fixed_t quarter = SR_INT32_TO_FIXED(90);
    if (scene_camera && !orbit) { return "camera"; }
    if (pitch == quarter) { return "top"; }
    if (pitch == -quarter) { return "bottom"; }
    if (pitch != 0 || yaw % quarter != 0) { return ""; }
    return sides[(yaw / quarter + 4) % 4];
}

// Text about a point, with a shadow so that it shows on any background.
static void gizmo_text(sr_backbuffer_t* backbuffer, const char* text, int32_t middle_x, int32_t middle_y)
{
    const uint32_t length = (uint32_t)strlen(text);
    const int32_t width = (int32_t)nk_font.width(nk_font.userdata, nk_font.height, text, (int)length);
    const int32_t top = middle_y - font->y_advance / 2;
    for (int32_t shadow = 1; shadow >= 0; --shadow)
    {
        sr_draw_text(backbuffer, SR_CLIP_CHECKED_NONE, length, text, (int16_t)(middle_x - width / 2 + shadow), (int16_t)(top + font->baseline + shadow),
            0, 0, font, shadow != 0 ? sr_pack_pixel(20, 20, 20) : sr_pack_pixel(240, 240, 240));
    }
}

static void draw_camera_gizmo(sr_backbuffer_t* backbuffer)
{
    int32_t x, y;
    if (!gizmo_place(&x, &y)) { return; }
    sr_fixed_t axes[3][3];
    gizmo_axes(axes);
    const int32_t hovered = drag != DRAG_NONE || nk_window_is_any_hovered(&nk) ? GIZMO_NONE :
        gizmo_hit((int32_t)nk.input.mouse.pos.x, (int32_t)nk.input.mouse.pos.y);
    draw_gizmo_mesh(backbuffer, &gizmo_cube, hovered == GIZMO_CUBE ? GIZMO_MATERIAL_HOVERED : GIZMO_MATERIAL_CUBE, x, y, GIZMO_RADIUS, axes, 2, false);
    for (int32_t part = 0; part < 6; ++part)
    {
        if (gizmo_end_on(axes[part % 3])) { continue; }
        const int32_t material = part == hovered ? GIZMO_MATERIAL_HOVERED : part < 3 ? part : GIZMO_MATERIAL_BACK;
        draw_gizmo_mesh(backbuffer, &gizmo_cone, material, x, y, GIZMO_RADIUS, axes, part % 3, part >= 3);
    }
    static const char* const letters[3] = { "x", "y", "z" };
    for (int32_t axis = 0; axis < 3; ++axis)
    {
        if (gizmo_end_on(axes[axis])) { continue; }
        const int32_t along_x = axes[axis][0] * (GIZMO_RADIUS + 10) / SR_FIXED_1;
        const int32_t along_y = axes[axis][1] * (GIZMO_RADIUS + 10) / SR_FIXED_1;
        gizmo_text(backbuffer, letters[axis], x + along_x, y - along_y);
    }
    char text[32];
    const char* name = view_name();
    const bool perspective = world->drawn_camera.projection.type == SR_3D_PROJECTION_PERSPECTIVE;
    snprintf(text, sizeof(text), "%s%s%s", name, name[0] != 0 ? ", " : "", perspective ? "persp" : "iso");
    gizmo_text(backbuffer, text, x, y + GIZMO_MARGIN + ROW_HEIGHT / 2);
}

// Draws both gizmos over the world, each with depths of its own.
static void draw_gizmos(sr_backbuffer_t* backbuffer)
{
    if (world == NULL) { return; }
    sr_3d_z_buffer_clear(outline_z_buffer);
    draw_origin_gizmo(backbuffer);
    sr_3d_clear(backbuffer, outline_z_buffer, 0, .z_buffer_only = true);
    draw_camera_gizmo(backbuffer);
}

// ---------------------------------------------------------------------------------------------
// Packs and worlds

// Forgets the edits of the world about to go. The pack's materials' stay, as the materials do, but not
// those of the nodes' own copies.
static void forget_world_edits(void)
{
    int32_t kept = 0;
    int32_t kept_done = 0;
    for (int32_t i = 0; i < edits_count; ++i)
    {
        if (edits[i].kind != EDIT_MATERIAL) { continue; }
        edits[kept] = edits[i];
        edits[kept].node = SR_3D_WORLD_NODE_NONE;
        ++kept;
        if (i < undo_done) { ++kept_done; }
    }
    edits_count = kept;
    undo_done = kept_done;
    edit_open = false;
}

static void forget_tracks(void)
{
    if (tracks != NULL) { display->allocator.free(display->allocator.data, tracks); }
    tracks = NULL;
    tracks_count = 0;
    tracks_node = SR_3D_WORLD_NODE_NONE;
}

static void show_none(void)
{
    forget_world_edits();
    forget_tracks();
    track_property = -1;
    sr_3d_world_destroy(world);
    world = NULL;
    memset(&shown_prefab, 0, sizeof(shown_prefab));
    shown_instance = SR_3D_WORLD_NODE_NONE;
    shown = false;
    selected = SR_3D_WORLD_NODE_NONE;
    inspected = SR_3D_WORLD_NODE_NONE;
    inspected_material = NULL;
    inspected_asset = NULL;
    viewer_lights[0] = viewer_lights[1] = SR_3D_WORLD_NODE_NONE;
    scene_camera = false;
}

// Adds the viewer's lights, the first shining from above and to the right of where the camera starts.
static void add_viewer_lights(void)
{
    memset(viewer_light_objects, 0, sizeof(viewer_light_objects));
    viewer_light_objects[0].color = (sr_3d_color_t){ SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 };
    viewer_light_objects[0].type = SR_3D_NODE_LIGHT_DIRECTIONAL;
    viewer_light_objects[1].color = (sr_3d_color_t){ SR_FIXED_1 / 5, SR_FIXED_1 / 5, SR_FIXED_1 / 5 };
    viewer_light_objects[1].type = SR_3D_NODE_LIGHT_AMBIENT;
    for (uint32_t i = 0; i < 2; ++i) { viewer_lights[i] = sr_3d_world_node_add(world, SR_3D_NODE_KIND_LIGHT, &viewer_light_objects[i], world->root); }
    if (viewer_lights[0] == SR_3D_WORLD_NODE_NONE) { return; }
    sr_3d_quaternion_t down, round;
    sr_3d_quaternion_rotation(&down, -PITCH_START - SR_INT32_TO_FIXED(20), SR_FIXED_1, 0, 0);
    sr_3d_quaternion_rotation(&round, YAW_START + SR_INT32_TO_FIXED(30), 0, SR_FIXED_1, 0);
    sr_3d_quaternion_multiply(&sr_3d_world_node(world, viewer_lights[0])->placement.rotation, &round, &down);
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
        const sr_3d_scene_t* scene = (const sr_3d_scene_t*)object;
        if (scene->environment != NULL) { shown_prefab = *scene->environment; }
        world = sr_3d_world_create(scene, display->allocator);
        if (world != NULL) { shown_instance = world->root; }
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
        shown_prefab = *prefab;
        world = sr_3d_world_create(NULL, display->allocator);
        if (world != NULL)
        {
            world->clear = SR_3D_SCENE_CLEAR_COLOR;
            world->background_color[0] = 30;
            world->background_color[1] = 34;
            world->background_color[2] = 46;
            shown_instance = sr_3d_world_instantiate(world, &shown_prefab, world->root);
            if (shown_instance == SR_3D_WORLD_NODE_NONE)
            {
                sr_3d_world_destroy(world);
                world = NULL;
            }
            else if (type == SR_ASSETS_TYPE_MESH) { selected = sr_3d_world_instance_node(world, shown_instance, 1); }
        }
        bool lit = false;
        for (uint32_t i = 0; i < prefab->lights_count; ++i) { lit = lit || prefab->lights[i].type != SR_3D_NODE_LIGHT_AMBIENT; }
        if (world != NULL && !lit) { add_viewer_lights(); }
    }
    if (world == NULL)
    {
        snprintf(pack_error, sizeof(pack_error), "out of memory for that world");
        return;
    }
    shown = true;
    ++shown_count;
    shown_type = type;
    shown_id = id;
    scene_camera = world->camera != SR_3D_WORLD_NODE_NONE;
    orbit = !scene_camera;
    frame_world();
}

// Adds an item to a list, unless it is NULL or there already.
static void list_add(pack_list_t* list, const void* item)
{
    if (item == NULL) { return; }
    for (uint32_t i = 0; i < list->count; ++i)
    {
        if (list->items[i] == item) { return; }
    }
    if (list->count == list->capacity)
    {
        const uint32_t capacity = list->capacity > 0 ? 2 * list->capacity : 64;
        const void** items = (const void**)display->allocator.allocate(display->allocator.data, capacity * sizeof(*items));
        assert(items != NULL);
        if (list->count > 0) { memcpy(items, list->items, list->count * sizeof(*items)); }
        if (list->items != NULL) { display->allocator.free(display->allocator.data, list->items); }
        list->items = items;
        list->capacity = capacity;
    }
    list->items[list->count++] = item;
}

static void list_free(pack_list_t* list)
{
    if (list->items != NULL) { display->allocator.free(display->allocator.data, list->items); }
    memset(list, 0, sizeof(*list));
}

static void list_add_named(pack_list_t* list, sr_assets_type_t type)
{
    for (uint32_t i = 0; i < sr_assets_count(assets, type); ++i) { list_add(list, sr_assets_at(assets, type, i, NULL)); }
}

// The image that a font's glyphs are in, or NULL if each has its own bits.
static const sr_backbuffer_t* font_image(const sr_font_t* held)
{
    return held->format != sr_font_concat_bitmaps ? (const sr_backbuffer_t*)held->data : NULL;
}

static void list_add_prefab(const sr_3d_prefab_t* prefab)
{
    if (prefab == NULL) { return; }
    for (uint32_t i = 0; i < prefab->meshes_count; ++i) { list_add(&pack_meshes, prefab->meshes[i]); }
    for (uint32_t i = 0; i < prefab->sprites_count; ++i) { list_add(&pack_sprites, prefab->sprites[i]); }
    for (uint32_t a = 0; a < prefab->animations_count; ++a)
    {
        const sr_3d_prefab_animation_t* animation = &prefab->animations[a];
        for (uint32_t i = 0; i < animation->clips_count; ++i) { list_add(&pack_clips, &animation->clips[i]); }
    }
}

// Lists what the loaded pack holds, but for its prefabs and scenes. Clips are in the order of what plays them.
static void list_pack(void)
{
    list_add_named(&pack_meshes, SR_ASSETS_TYPE_MESH);
    list_add_named(&pack_sprites, SR_ASSETS_TYPE_SPRITE);
    for (uint32_t i = 0; i < sr_assets_count(assets, SR_ASSETS_TYPE_PREFAB); ++i)
    {
        list_add_prefab((const sr_3d_prefab_t*)sr_assets_at(assets, SR_ASSETS_TYPE_PREFAB, i, NULL));
    }
    for (uint32_t i = 0; i < sr_assets_count(assets, SR_ASSETS_TYPE_SCENE); ++i)
    {
        list_add_prefab(((const sr_3d_scene_t*)sr_assets_at(assets, SR_ASSETS_TYPE_SCENE, i, NULL))->environment);
    }

    list_add_named(&pack_materials, SR_ASSETS_TYPE_MATERIAL);
    for (uint32_t m = 0; m < pack_meshes.count; ++m)
    {
        const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)pack_meshes.items[m];
        for (uint32_t i = 0; i < mesh->submeshes_count; ++i) { list_add(&pack_materials, mesh->submeshes[i].material); }
        for (uint32_t i = 0; i < mesh->clips_count; ++i) { list_add(&pack_clips, &mesh->clips[i]); }
    }
    list_add_named(&pack_clips, SR_ASSETS_TYPE_CLIP);

    list_add_named(&pack_sheets, SR_ASSETS_TYPE_SHEET);
    for (uint32_t i = 0; i < pack_sprites.count; ++i) { list_add(&pack_sheets, ((const sr_3d_sprite_t*)pack_sprites.items[i])->sheet); }
    list_add_named(&pack_fonts, SR_ASSETS_TYPE_FONT);

    list_add_named(&pack_textures, SR_ASSETS_TYPE_TEXTURE);
    for (uint32_t i = 0; i < pack_materials.count; ++i) { list_add(&pack_textures, ((const sr_3d_material_t*)pack_materials.items[i])->diffuse_map); }
    for (uint32_t i = 0; i < pack_sheets.count; ++i) { list_add(&pack_textures, ((const sr_sprite_sheet_t*)pack_sheets.items[i])->image); }
    for (uint32_t i = 0; i < pack_fonts.count; ++i) { list_add(&pack_textures, font_image((const sr_font_t*)pack_fonts.items[i])); }

    if (pack_textures.count == 0) { return; }
    made_mipmaps = (uint8_t**)display->allocator.allocate(display->allocator.data, pack_textures.count * sizeof(*made_mipmaps));
    mipmaps_counts = (uint8_t*)display->allocator.allocate(display->allocator.data, pack_textures.count);
    assert(made_mipmaps != NULL && mipmaps_counts != NULL);
    for (uint32_t i = 0; i < pack_textures.count; ++i)
    {
        made_mipmaps[i] = NULL;
        mipmaps_counts[i] = ((const sr_backbuffer_t*)pack_textures.items[i])->mipmaps_count;
    }
}

// Draws one of the pack's textures with its mipmaps, or without them. One that has none is given its
// own: a copy of its pixels, with room for them, takes the place of the pack's until it is unloaded.
static void set_mipmapped(sr_backbuffer_t* texture, bool mipmapped)
{
    uint32_t index = 0;
    while (index < pack_textures.count && pack_textures.items[index] != texture) { ++index; }
    if (index == pack_textures.count) { return; }
    if (mipmapped && mipmaps_counts[index] == 0)
    {
        const size_t texel_bytes = (texture->type & sr_backbuffer_type_alpha) != 0 ? sizeof(sr_alpha_texel_t) : sizeof(sr_pixel_t);
        const size_t row_bytes = texture->width * texel_bytes;
        size_t bytes = row_bytes * texture->height;
        uint8_t count = 0;
        for (uint32_t w = texture->width, h = texture->height; w > 1 || h > 1; ++count)
        {
            w = w > 1 ? w / 2 : 1;
            h = h > 1 ? h / 2 : 1;
            bytes += w * h * texel_bytes;
        }
        uint8_t* pixels = (uint8_t*)display->allocator.allocate(display->allocator.data, bytes);
        if (pixels == NULL) { return; }
        for (uint32_t y = 0; y < texture->height; ++y) { memcpy(pixels + y * row_bytes, texture->buffer + (size_t)y * texture->pitch, row_bytes); }
        texture->buffer = pixels;
        texture->pitch = (uint16_t)row_bytes;
        texture->mipmaps_count = count;
        sr_pixmap_update_mipmaps(texture);
        made_mipmaps[index] = pixels;
        mipmaps_counts[index] = count;
    }
    texture->mipmaps_count = mipmapped ? mipmaps_counts[index] : 0;
}

static void unload_pack(void)
{
    show_none();
    for (uint32_t i = 0; i < pack_textures.count; ++i)
    {
        if (made_mipmaps[i] != NULL) { display->allocator.free(display->allocator.data, made_mipmaps[i]); }
    }
    if (made_mipmaps != NULL) { display->allocator.free(display->allocator.data, made_mipmaps); }
    if (mipmaps_counts != NULL) { display->allocator.free(display->allocator.data, mipmaps_counts); }
    made_mipmaps = NULL;
    mipmaps_counts = NULL;
    list_free(&pack_meshes);
    list_free(&pack_materials);
    list_free(&pack_textures);
    list_free(&pack_sprites);
    list_free(&pack_sheets);
    list_free(&pack_fonts);
    list_free(&pack_clips);
    edits_count = 0;                    // the materials' go with the pack
    undo_done = 0;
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
    sr_assets_error_t error;
    assets = sr_assets_load(pack_file.data, pack_file.size, display->allocator, .error = &error);
    if (assets == NULL)
    {
        char text[160];
        sr_assets_error_text(&error, text, sizeof(text));
        snprintf(pack_error, sizeof(pack_error), "%s doesn't load: %s", packs[index], text);
        platform_file_close(&pack_file);
        pack_file_open = false;
        return;
    }
    pack_index = index;
    list_pack();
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
// The pack's clips

static sr_3d_world_node_handle_t shown_node(uint32_t index)
{
    return index == 0 ? shown_instance : sr_3d_world_instance_node(world, shown_instance, index);
}

// Whether a clip is one of a run of them, and which.
static bool clip_among(const sr_3d_animation_clip_t* clip, const sr_3d_animation_clip_t* clips, uint32_t count, uint32_t* index)
{
    for (uint32_t i = 0; i < count; ++i)
    {
        if (&clips[i] == clip)
        {
            *index = i;
            return true;
        }
    }
    return false;
}

// The animation of a prefab that plays a clip, of its own or of a mesh whose skin it poses, and the clip's
// index in it, or NULL if none does.
static const sr_3d_prefab_animation_t* prefab_clip(const sr_3d_prefab_t* prefab, const sr_3d_animation_clip_t* clip, uint32_t* index)
{
    for (uint32_t a = 0; a < prefab->animations_count; ++a)
    {
        if (clip_among(clip, prefab->animations[a].clips, prefab->animations[a].clips_count, index)) { return &prefab->animations[a]; }
    }
    for (uint32_t n = 1; n < prefab->nodes_count; ++n)
    {
        const sr_3d_node_t* node = &prefab->nodes[n];
        if (node->kind != SR_3D_NODE_KIND_MESH || (node->flags & SR_3D_NODE_SKIN_POSED_BY_ANIMATION) == 0) { continue; }
        const sr_3d_mesh_t* mesh = prefab->meshes[node->object];
        if (clip_among(clip, mesh->clips, mesh->clips_count, index)) { return &prefab->animations[node->animation]; }
    }
    return NULL;
}

// The node in the world that a clip is played on, and its index there, or SR_3D_WORLD_NODE_NONE.
static sr_3d_world_node_handle_t clip_node(const sr_3d_animation_clip_t* clip, uint32_t* index)
{
    const sr_3d_prefab_animation_t* animation = world != NULL ? prefab_clip(&shown_prefab, clip, index) : NULL;
    const sr_3d_world_node_handle_t node = animation != NULL ? shown_node(animation->node) : SR_3D_WORLD_NODE_NONE;
    if (sr_3d_world_node(world, node) == NULL) { return SR_3D_WORLD_NODE_NONE; }
    // A posed mesh can have more clips than what poses it.
    const sr_3d_animator_t* animator = sr_3d_world_node_animator(world, node);
    return animator != NULL && *index < animator->clips_count ? node : SR_3D_WORLD_NODE_NONE;
}

// The node whose animations change another or pose its skin, or SR_3D_WORLD_NODE_NONE.
static sr_3d_world_node_handle_t animated_by(sr_3d_world_node_handle_t changed)
{
    const sr_3d_prefab_t* prefab = &shown_prefab;
    for (uint32_t a = 0; a < prefab->animations_count; ++a)
    {
        const sr_3d_prefab_animation_t* animation = &prefab->animations[a];
        for (uint32_t c = 0; c < animation->channels_count; ++c)
        {
            if (shown_node(animation->channels[c].node) == changed) { return shown_node(animation->node); }
        }
    }
    for (uint32_t n = 1; n < prefab->nodes_count; ++n)
    {
        const sr_3d_node_t* node = &prefab->nodes[n];
        if ((node->flags & SR_3D_NODE_SKIN_POSED_BY_ANIMATION) != 0 && shown_node(n) == changed) { return shown_node(prefab->animations[node->animation].node); }
    }
    return SR_3D_WORLD_NODE_NONE;
}

// The selected node if it plays an animation, else the one whose animation changes it, else the first
// node in the world that plays one.
static sr_3d_world_node_handle_t animated_node(void)
{
    if (sr_3d_world_node(world, selected) != NULL)
    {
        if (sr_3d_world_node_animator(world, selected) != NULL) { return selected; }
        const sr_3d_world_node_handle_t by = animated_by(selected);
        if (by != SR_3D_WORLD_NODE_NONE && sr_3d_world_node_animator(world, by) != NULL) { return by; }
    }
    for (sr_3d_world_node_handle_t n = world->root; n != SR_3D_WORLD_NODE_NONE; n = sr_3d_world_node_next(world, world->root, n, false))
    {
        if (sr_3d_world_node_animator(world, n) != NULL) { return n; }
    }
    return SR_3D_WORLD_NODE_NONE;
}

// The mesh, else the prefab, else the scene that can be shown to play a clip, and the clip's index in
// it. Returns false if the pack has none.
static bool clip_owner(const sr_3d_animation_clip_t* clip, sr_assets_type_t* type, uint32_t* id, uint32_t* index)
{
    static const sr_assets_type_t types[] = { SR_ASSETS_TYPE_MESH, SR_ASSETS_TYPE_PREFAB, SR_ASSETS_TYPE_SCENE };
    for (size_t t = 0; t < sizeof(types) / sizeof(*types); ++t)
    {
        *type = types[t];
        for (uint32_t i = 0; i < sr_assets_count(assets, types[t]); ++i)
        {
            const void* object = sr_assets_at(assets, types[t], i, id);
            if (types[t] == SR_ASSETS_TYPE_MESH)
            {
                const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)object;
                if (clip_among(clip, mesh->clips, mesh->clips_count, index)) { return true; }
                continue;
            }
            const sr_3d_prefab_t* prefab = types[t] == SR_ASSETS_TYPE_PREFAB ? (const sr_3d_prefab_t*)object : ((const sr_3d_scene_t*)object)->environment;
            if (prefab != NULL && prefab_clip(prefab, clip, index) != NULL) { return true; }
        }
    }
    return false;
}

// A clip as the pack's list shows it: its whole name, else its owner's and its index there.
static void pack_clip_text(const sr_3d_animation_clip_t* clip, char* text, size_t size)
{
    const uint32_t id = asset_id(SR_ASSETS_TYPE_CLIP, clip);
    sr_assets_type_t type;
    uint32_t owner, index;
    if (id != 0) { id_text(id, text, size); }
    else if (clip_owner(clip, &type, &owner, &index))
    {
        char name[96];
        id_text(owner, name, sizeof(name));
        snprintf(text, size, "%s, clip %u", name, (unsigned)index);
    }
    else { snprintf(text, size, "unnamed"); }
}

// ---------------------------------------------------------------------------------------------
// The windows

enum { WINDOW_PACK, WINDOW_HIERARCHY, WINDOW_INSPECTOR, WINDOW_ANIMATION, WINDOWS_COUNT };
static const char* const window_titles[WINDOWS_COUNT] = { "Pack", "Hierarchy", "Inspector", "Animation" };

// Where each window goes, and the height that would show all it holds, from the last frame.
static struct nk_rect window_places[WINDOWS_COUNT];
static int32_t window_needs[WINDOWS_COUNT];

#define WINDOW_FLAGS (NK_WINDOW_BORDER | NK_WINDOW_MOVABLE | NK_WINDOW_SCALABLE | NK_WINDOW_MINIMIZABLE | NK_WINDOW_TITLE)

// The heights of two windows that share a column: what each needs, or if both don't fit, half of it
// and whatever the other leaves.
static void share_column(int32_t height, int32_t upper, int32_t heights[2])
{
    const int32_t space = height > 3 * WINDOW_GAP ? height - 3 * WINDOW_GAP : 0;
    const int32_t needs[2] = { window_needs[upper], window_needs[upper + 1] };
    const int32_t most = space - needs[1] > space / 2 ? space - needs[1] : space / 2;
    heights[0] = needs[0] < most ? needs[0] : most;
    heights[1] = needs[1] < space - heights[0] ? needs[1] : space - heights[0];
}

// Places the windows round the edges of the backbuffer, no larger than what they hold: the pack
// over the hierarchy on the left, the inspector over the animation on the right. One that was moved
// or resized stays as far from its place as it was, but within reach.
static void layout_windows(int32_t width, int32_t height)
{
    int32_t left[2], right[2];
    share_column(height, WINDOW_PACK, left);
    share_column(height, WINDOW_INSPECTOR, right);
    const int32_t right_x = width - RIGHT_WIDTH - WINDOW_GAP;
    const struct nk_rect places[WINDOWS_COUNT] = {
        [WINDOW_PACK] = nk_recti(WINDOW_GAP, WINDOW_GAP, LEFT_WIDTH, (int)left[0]),
        [WINDOW_HIERARCHY] = nk_recti(WINDOW_GAP, (int)(left[0] + 2 * WINDOW_GAP), LEFT_WIDTH, (int)left[1]),
        [WINDOW_INSPECTOR] = nk_recti((int)right_x, WINDOW_GAP, RIGHT_WIDTH, (int)right[0]),
        [WINDOW_ANIMATION] = nk_recti((int)right_x, (int)(right[0] + 2 * WINDOW_GAP), RIGHT_WIDTH, (int)right[1]),
    };
    for (int32_t i = 0; i < WINDOWS_COUNT; ++i)
    {
        const struct nk_rect was = window_places[i];
        struct nk_rect bounds = places[i];
        window_places[i] = bounds;
        const struct nk_window* window = nk_window_find(&nk, window_titles[i]);
        if (window == NULL || memcmp(&was, &bounds, sizeof(was)) == 0) { continue; }    // nk_begin places a new one
        const int32_t x = (int32_t)(window->bounds.x - was.x), y = (int32_t)(window->bounds.y - was.y);
        const int32_t w = (int32_t)(window->bounds.w - was.w), h = (int32_t)(window->bounds.h - was.h);
        if (x != 0 || y != 0 || w != 0 || h != 0)
        {
            const int32_t new_w = clamp((int32_t)bounds.w + w, 120, width > 120 ? width : 120);
            const int32_t new_h = clamp((int32_t)bounds.h + h, 80, height > 80 ? height : 80);
            bounds = nk_recti((int)clamp((int32_t)bounds.x + x, 0, width > new_w ? width - new_w : 0),
                (int)clamp((int32_t)bounds.y + y, 0, height > new_h ? height - new_h : 0), (int)new_w, (int)new_h);
        }
        nk_window_set_bounds(&nk, window_titles[i], bounds);
    }
}

// Starts a window. window_end follows it, with what this returned: whether its contents show.
static bool window_begin(int32_t window)
{
    return nk_begin(&nk, window_titles[window], window_places[window], WINDOW_FLAGS);
}

// Ends a window, noting the height its contents need.
static void window_end(int32_t window, bool open)
{
    if (open)
    {
        const struct nk_panel* layout = nk.current->layout;
        const float contents = layout->at_y + layout->row.height - layout->bounds.y;
        window_needs[window] = (int32_t)(nk.current->bounds.h - layout->bounds.h + contents) + 8;
    }
    nk_end(&nk);
}

// The size of the list that the combo box about to be drawn opens: its own width, and down to the
// backbuffer's edge at most.
static struct nk_vec2 list_size(void)
{
    const struct nk_rect box = nk_widget_bounds(&nk);
    const int32_t below = display->backbuffer->height - (int32_t)(box.y + box.h) - WINDOW_GAP;
    return nk_vec2(box.w, (float)clamp(below, 40, 200));
}

// Starts the list of one type's assets. A long one starts closed, so that the headings of those under
// it show. nk_tree_pop() ends it if this returns true.
static bool list_begin(const char* title, sr_assets_type_t type, uint32_t count)
{
    enum { OPEN_MAX = 12 };
    if (count == 0) { return false; }
    // Each pack's are opened and closed on their own.
    const int32_t key = pack_index * SR_ASSETS_TYPE_NAMES + (int32_t)type;
    return nk_tree_push_id(&nk, NK_TREE_TAB, title, count > OPEN_MAX ? NK_MINIMIZED : NK_MAXIMIZED, (int)key);
}

// An asset's line to choose. As several lists can have the same name, a script can also call it
// "text/list", such as "coins/Textures". list is NULL for a line that isn't in one.
static bool asset_line(const char* list, const char* text, nk_bool* chosen)
{
    const struct nk_rect bounds = nk_widget_bounds(&nk);
    const bool clicked = nk_selectable_label(&nk, text, NK_TEXT_LEFT, chosen);
    if (list != NULL) { nk_backbuffer_name_part(&nk, list, bounds); }
    return clicked;
}

// One type's assets, each a line that shows it when clicked.
static void asset_list(const char* title, sr_assets_type_t type)
{
    const uint32_t count = sr_assets_count(assets, type);
    if (list_begin(title, type, count))
    {
        nk_layout_row_dynamic(&nk, ROW, 1);
        for (uint32_t i = 0; i < count; ++i)
        {
            uint32_t id;
            sr_assets_at(assets, type, i, &id);
            char text[96];
            id_text(id, text, sizeof(text));
            nk_bool chosen = shown && shown_type == type && shown_id == id;
            if (asset_line(title, text, &chosen) && chosen) { show(type, id); }
        }
        nk_tree_pop(&nk);
    }
}

// A colour as a pixel's, each part at most 255.
static struct nk_color swatch_color(const sr_3d_color_t* color)
{
    return nk_rgb((int)clamp((int32_t)((int64_t)color->r * 255 / SR_FIXED_1), 0, 255), (int)clamp((int32_t)((int64_t)color->g * 255 / SR_FIXED_1), 0, 255),
        (int)clamp((int32_t)((int64_t)color->b * 255 / SR_FIXED_1), 0, 255));
}

// The pixels of a sprite sheet's frame, to draw as an image. A frame without any gives its image's
// first pixel.
static struct nk_image frame_image(const sr_sprite_sheet_t* sheet, uint32_t frame)
{
    const sr_sprite_frame_t rect = sr_sprite_sheet_frame(sheet, frame);
    return nk_subimage_ptr((void*)sheet->image, sheet->image->width, sheet->image->height, nk_rect(rect.x, rect.y, rect.w > 0 ? rect.w : 1, rect.h > 0 ? rect.h : 1));
}

// A line to choose, after a small picture, or if that is NULL a swatch of a colour. chosen is whether
// it is, before and after, and list the list that it is in or NULL (asset_line). Returns whether it was clicked.
static bool pictured_row(const char* list, const struct nk_image* picture, const sr_3d_color_t* color, const char* text, nk_bool* chosen)
{
    nk_layout_row_template_begin(&nk, ROW);
    nk_layout_row_template_push_static(&nk, ROW);
    nk_layout_row_template_push_dynamic(&nk);
    nk_layout_row_template_end(&nk);
    nk_backbuffer_name_widget(&nk, NULL);
    if (picture != NULL) { nk_image(&nk, *picture); }
    else
    {
        struct nk_rect swatch;
        if (nk_widget(&swatch, &nk) != NK_WIDGET_INVALID) { nk_fill_rect(nk_window_get_canvas(&nk), swatch, 0, swatch_color(color)); }
    }
    return asset_line(list, text, chosen);
}

// A material's line to choose, with a picture of its texture or a swatch of its diffuse colour.
static bool material_row(const char* list, const sr_3d_material_t* material, const char* text, nk_bool* chosen)
{
    if (material->diffuse_map == NULL) { return pictured_row(list, NULL, &material->diffuse, text, chosen); }
    const struct nk_image picture = nk_image_ptr((void*)material->diffuse_map);
    return pictured_row(list, &picture, NULL, text, chosen);
}

// Shows one of the pack's assets in the inspector, in place of the node selected.
static void inspect_asset(sr_assets_type_t type, const void* object)
{
    selected = SR_3D_WORLD_NODE_NONE;
    inspected_asset = object;
    inspected_asset_type = type;
    inspected_asset_opened = true;
    inspected_frame = 0;
    inspected_level = 0;
}

// The node to select for a clip played on another: the mesh whose clip it is, if the Animation panel then
// shows what plays it, else the node that it is played on.
static sr_3d_world_node_handle_t clip_subject(const sr_3d_animation_clip_t* clip, sr_3d_world_node_handle_t node)
{
    const sr_3d_prefab_t* prefab = &shown_prefab;
    for (uint32_t n = 1; n < prefab->nodes_count; ++n)
    {
        if (prefab->nodes[n].kind != SR_3D_NODE_KIND_MESH) { continue; }
        const sr_3d_mesh_t* mesh = prefab->meshes[prefab->nodes[n].object];
        uint32_t index;
        if (!clip_among(clip, mesh->clips, mesh->clips_count, &index)) { continue; }
        const sr_3d_world_node_handle_t subject = shown_node(n);
        if (sr_3d_world_node(world, subject) != NULL && sr_3d_world_node_animator(world, subject) == NULL && animated_by(subject) == node) { return subject; }
    }
    return node;
}

// Plays a clip from its start, in the world if something there has it, else in its owner's, and selects and
// frames what it is of, as a double click does. One that nothing plays is shown in the inspector.
static void play_clip(const sr_3d_animation_clip_t* clip)
{
    uint32_t index;
    sr_3d_world_node_handle_t node = clip_node(clip, &index);
    sr_assets_type_t type;
    uint32_t owner;
    if (node == SR_3D_WORLD_NODE_NONE && clip_owner(clip, &type, &owner, &index))
    {
        show(type, owner);
        node = clip_node(clip, &index);
    }
    if (node == SR_3D_WORLD_NODE_NONE)
    {
        inspect_asset(SR_ASSETS_TYPE_CLIP, clip);
        return;
    }
    sr_3d_world_node_play(world, node, index, 0, play_once ? SR_3D_PLAY_ONCE : SR_3D_PLAY_FROM_START);
    sr_3d_world_node_animator(world, node)->paused = false;
    selected = clip_subject(clip, node);
    frame_selected();
}

// Whether a clip is the one that the Animation panel shows.
static bool clip_shown(const sr_3d_animation_clip_t* clip)
{
    uint32_t index;
    const sr_3d_world_node_handle_t node = clip_node(clip, &index);
    return node != SR_3D_WORLD_NODE_NONE && node == animated_node() && sr_3d_world_node_animator(world, node)->clip == index;
}

// The pack's assets of a type that the inspector shows, each a line that opens it there when clicked.
static void inspected_list(const char* title, sr_assets_type_t type, const pack_list_t* list)
{
    if (!list_begin(title, type, list->count)) { return; }
    for (uint32_t i = 0; i < list->count; ++i)
    {
        const void* object = list->items[i];
        nk_bool chosen = object == inspected_asset || (type == SR_ASSETS_TYPE_CLIP && clip_shown((const sr_3d_animation_clip_t*)object));
        bool clicked = false;
        char text[160];
        switch (type)
        {
        case SR_ASSETS_TYPE_MATERIAL:
            material_text((const sr_3d_material_t*)object, text, sizeof(text));
            clicked = material_row(title, (const sr_3d_material_t*)object, text, &chosen);
            break;
        case SR_ASSETS_TYPE_TEXTURE:
        {
            const struct nk_image picture = nk_image_ptr((void*)object);
            texture_text((const sr_backbuffer_t*)object, text, sizeof(text));
            clicked = pictured_row(title, &picture, NULL, text, &chosen);
            break;
        }
        case SR_ASSETS_TYPE_SHEET:
        case SR_ASSETS_TYPE_SPRITE:
        {
            const sr_3d_sprite_t* sprite = type == SR_ASSETS_TYPE_SPRITE ? (const sr_3d_sprite_t*)object : NULL;
            const sr_sprite_sheet_t* sheet = sprite != NULL ? sprite->sheet : (const sr_sprite_sheet_t*)object;
            const struct nk_image picture = frame_image(sheet, 0);
            if (sprite != NULL) { sprite_text(sprite, text, sizeof(text)); } else { sheet_text(sheet, text, sizeof(text)); }
            clicked = pictured_row(title, &picture, NULL, text, &chosen);
            break;
        }
        default:
            if (type == SR_ASSETS_TYPE_CLIP) { pack_clip_text((const sr_3d_animation_clip_t*)object, text, sizeof(text)); }
            else { id_text(asset_id(type, object), text, sizeof(text)); }
            nk_layout_row_dynamic(&nk, ROW, 1);
            clicked = asset_line(title, text, &chosen);
            break;
        }
        if (!clicked) { continue; }
        if (type == SR_ASSETS_TYPE_CLIP) { play_clip((const sr_3d_animation_clip_t*)object); } else { inspect_asset(type, object); }
    }
    nk_tree_pop(&nk);
}

static void pack_window(void)
{
    const bool open = window_begin(WINDOW_PACK);
    if (open)
    {
        nk_layout_row_dynamic(&nk, ROW + 4, 1);
        if (nk_combo_begin_label(&nk, pack_index >= 0 ? packs[pack_index] : "choose a pack", list_size()))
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
            inspected_list("Sprites", SR_ASSETS_TYPE_SPRITE, &pack_sprites);
            inspected_list("Clips", SR_ASSETS_TYPE_CLIP, &pack_clips);
            inspected_list("Materials", SR_ASSETS_TYPE_MATERIAL, &pack_materials);
            inspected_list("Textures", SR_ASSETS_TYPE_TEXTURE, &pack_textures);
            inspected_list("Sprite sheets", SR_ASSETS_TYPE_SHEET, &pack_sheets);
            inspected_list("Fonts", SR_ASSETS_TYPE_FONT, &pack_fonts);
        }
    }
    window_end(WINDOW_PACK, open);
}

// A node and, if it is open, those under it. A click selects it before they are gone through, as one
// of them may be what was clicked, and a double click frames it.
static void hierarchy_node(sr_3d_world_node_handle_t handle, bool top)
{
    const sr_3d_world_node_t* node = sr_3d_world_node(world, handle);
    char text[96];
    node_text(handle, text, sizeof(text));
    const nk_bool was_chosen = handle == selected;
    nk_bool chosen = was_chosen;
    bool open = false;
    if (node->first_child != SR_3D_WORLD_NODE_NONE)
    {
        // Nodes start closed but for the first, and in a mesh's world, whose node is selected.
        const uint32_t key[2] = { shown_count, handle };
        const enum nk_collapse_states state = top || shown_type == SR_ASSETS_TYPE_MESH ? NK_MAXIMIZED : NK_MINIMIZED;
        open = nk_tree_element_push_hashed(&nk, NK_TREE_NODE, text, state, &chosen, (const char*)key, (int)sizeof(key), 0);
    }
    else
    {
        nk_layout_row_dynamic(&nk, ROW, 1);
        nk_selectable_label(&nk, text, NK_TEXT_LEFT, &chosen);
    }
    // A click turns chosen over, whether it was or not.
    if (chosen != was_chosen)
    {
        selected = handle;
        if (nk_input_is_mouse_pressed(&nk.input, NK_BUTTON_DOUBLE)) { frame_selected(); }
    }
    if (!open) { return; }
    for (sr_3d_world_node_handle_t child = node->first_child; child != SR_3D_WORLD_NODE_NONE; child = sr_3d_world_node(world, child)->next_sibling)
    {
        hierarchy_node(child, false);
    }
    nk_tree_element_pop(&nk);
}

static void hierarchy_window(void)
{
    const bool open = window_begin(WINDOW_HIERARCHY);
    if (open)
    {
        if (world != NULL) { hierarchy_node(world->root, true); }
    }
    window_end(WINDOW_HIERARCHY, open);
}

// Starts a property's line in the inspector: its name, then as many columns of the same width.
static void property_row(const char* name, int32_t columns)
{
    nk_layout_row_template_begin(&nk, ROW);
    nk_layout_row_template_push_static(&nk, PROPERTY_NAME_WIDTH);
    for (int32_t c = 0; c < columns; ++c) { nk_layout_row_template_push_dynamic(&nk); }
    nk_layout_row_template_end(&nk);
    nk_label(&nk, name, NK_TEXT_LEFT);
}

static void property_text(const char* name, const char* value)
{
    property_row(name, 1);
    nk_label(&nk, value, NK_TEXT_LEFT);
}

static void property_count(const char* name, uint32_t value)
{
    property_row(name, 1);
    nk_labelf(&nk, NK_TEXT_LEFT, "%u", (unsigned)value);
}

static void property_fixed(const char* name, sr_fixed_t value)
{
    char text[FIELD_TEXT_MAX];
    decimal_text(to_thousandths(value), text, sizeof(text));
    property_text(name, text);
}

// A line between the inspector's sections.
static void separator(void)
{
    nk_layout_row_dynamic(&nk, 1, 1);
    nk_rule_horizontal(&nk, nk.style.window.border_color, nk_false);
}

// The line above a group of properties.
static void group_title(const char* title)
{
    nk_layout_row_dynamic(&nk, ROW, 1);
    nk_label_colored(&nk, title, NK_TEXT_LEFT, GROUP_TITLE);
}

// A number and the label before it, typed in its field or changed by dragging the label: by step
// thousandths a pixel, and to within limit thousandths of 0. f is its field. Returns whether it
// changed. A script calls the field name, and the label "name/label".
static bool edit_number(const char* name, const char* label, nk_flags align, int32_t f, sr_fixed_t* value, int32_t step, int32_t limit)
{
    bool changed = false;
    const struct nk_rect bounds = nk_widget_bounds(&nk);
    nk_label(&nk, label, align);
    const int32_t pixels = (int32_t)nk.input.mouse.delta.x;
    if (pixels != 0 && nk_window_has_focus(&nk) && nk_input_has_mouse_click_down_in_rect(&nk.input, NK_BUTTON_LEFT, bounds, nk_true))
    {
        int64_t dragged = to_thousandths(*value) + (int64_t)pixels * step;
        if (dragged > limit) { dragged = limit; } else if (dragged < -limit) { dragged = -limit; }
        *value = from_thousandths((int32_t)dragged);
        changed = true;
    }

    // The value's text, until the field is typed in: then what was typed, which sets the value at
    // each change that leaves a number.
    char was[FIELD_TEXT_MAX];
    if (!field_active[f]) { decimal_text(to_thousandths(*value), field_text[f], FIELD_TEXT_MAX); }
    memcpy(was, field_text[f], sizeof(was));
    nk_backbuffer_name_widget(&nk, name);
    const nk_flags state = nk_edit_string_zero_terminated(&nk, (nk_flags)NK_EDIT_FIELD | (nk_flags)NK_EDIT_SIG_ENTER | (nk_flags)NK_EDIT_AUTO_SELECT,
        field_text[f], FIELD_TEXT_MAX, nk_filter_float);
    nk_backbuffer_name_part(&nk, "label", bounds);
    field_active[f] = (state & NK_EDIT_ACTIVE) != 0;
    int32_t typed;
    if (strcmp(was, field_text[f]) != 0 && decimal_parse(field_text[f], limit, &typed))
    {
        *value = from_thousandths(typed);
        changed = true;
    }
    if (state & NK_EDIT_COMMITED)
    {
        nk_edit_unfocus(&nk);
        field_active[f] = false;
    }
    return changed;
}

// Leaves the field being typed in, whose value is about to be another's.
static void stop_typing(void)
{
    nk_edit_unfocus(&nk);
    memset(field_active, 0, sizeof(field_active));
}

// The field being typed in, or -1.
static int32_t typing_field(void)
{
    for (int32_t f = 0; f < FIELDS_COUNT; ++f)
    {
        if (field_active[f]) { return f; }
    }
    return -1;
}

static size_t edit_size(edit_kind_t kind)
{
    const edit_value_t* value = NULL;
    return kind == EDIT_NODE ? sizeof(value->node) : kind == EDIT_LIGHT ? sizeof(value->light) : sizeof(value->material);
}

// What a node's edits change, its padding 0 so that two compare by their bytes.
static void node_value(const sr_3d_world_node_t* node, edit_value_t* value)
{
    memset(value, 0, sizeof(*value));
    value->node.placement = node->placement;
    value->node.frame = node->frame;
    value->node.fade = node->fade;
    value->node.visible = node->visible;
    value->node.pickable = node->pickable;
}

// Notes an edit of the selected node or what it holds, if the two values differ: as more of the last
// one while that goes on, otherwise as a new one, in place of those undone. The values are taken
// either side of the widgets, so what an animation changes is never an edit.
static void note_edit(edit_kind_t kind, void* object, const edit_value_t* before, const edit_value_t* after)
{
    const size_t size = edit_size(kind);
    if (memcmp(before, after, size) == 0) { return; }
    const int32_t field = typing_field();
    edit_t* last = undo_done > 0 ? &edits[undo_done - 1] : NULL;
    if (!edit_open || last == NULL || last->kind != kind || last->node != selected || last->object != object || edit_field != field)
    {
        if (undo_done == UNDO_MAX)
        {
            memmove(edits, edits + 1, (UNDO_MAX - 1) * sizeof(*edits));
            --undo_done;
        }
        last = &edits[undo_done++];
        last->kind = kind;
        last->node = selected;
        last->object = object;
        memcpy(&last->before, before, size);
    }
    memcpy(&last->after, after, size);
    edits_count = undo_done;
    edit_open = true;
    edit_field = field;
}

// Undoes or redoes the steps asked for, selecting the node of the last, or showing the material that was
// edited without one. Returns the node's material, to open, or NULL if it wasn't of one.
static const sr_3d_material_t* undo_or_redo(void)
{
    const sr_3d_material_t* material = NULL;
    if (undo_steps != 0) { edit_open = false; }
    for (; undo_steps != 0; undo_steps += undo_steps < 0 ? 1 : -1)
    {
        const bool undo = undo_steps < 0;
        if (undo ? undo_done == 0 : undo_done == edits_count) { continue; }
        const edit_t* edit = &edits[undo ? undo_done - 1 : undo_done];
        undo_done += undo ? -1 : 1;
        const edit_value_t* value = undo ? &edit->before : &edit->after;
        if (edit->kind == EDIT_NODE)
        {
            sr_3d_world_node_t* node = sr_3d_world_node(world, edit->node);
            node->placement = value->node.placement;
            node->frame = value->node.frame;
            node->fade = value->node.fade;
            node->visible = value->node.visible;
            node->pickable = value->node.pickable;
        }
        else { memcpy(edit->object, value, edit_size(edit->kind)); }
        material = NULL;
        if (edit->node != SR_3D_WORLD_NODE_NONE)
        {
            selected = edit->node;
            if (edit->kind == EDIT_MATERIAL || edit->kind == EDIT_NODE_MATERIAL) { material = (const sr_3d_material_t*)edit->object; }
        }
        else { inspect_asset(SR_ASSETS_TYPE_MATERIAL, edit->object); }
    }
    return material;
}

// A property's line of count numbers, x, y and z or a texture's u and v, each as edit_number has it,
// by its letter. first is the index of the first one's field. Returns whether any changed.
static bool edit_vector(const char* name, int32_t first, sr_fixed_t* values, int32_t count, int32_t step, int32_t limit)
{
    static const char* const xyz[3] = { "X", "Y", "Z" };
    static const char* const uv[2] = { "U", "V" };
    const char* const* letters = count == 2 ? uv : xyz;
    bool changed = false;
    nk_layout_row_template_begin(&nk, ROW + 2);
    nk_layout_row_template_push_static(&nk, PROPERTY_NAME_WIDTH);
    for (int32_t k = 0; k < count; ++k)
    {
        nk_layout_row_template_push_static(&nk, 10);
        nk_layout_row_template_push_dynamic(&nk);
    }
    nk_layout_row_template_end(&nk);
    nk_label(&nk, name, NK_TEXT_LEFT);
    for (int32_t k = 0; k < count; ++k)
    {
        char field_name[64];
        snprintf(field_name, sizeof(field_name), "%s %s", name, letters[k]);
        if (edit_number(field_name, letters[k], NK_TEXT_CENTERED, first + k, &values[k], step, limit)) { changed = true; }
    }
    return changed;
}

// A property's line of a slider, with its value after it. Returns the value.
static int32_t edit_slider(const char* name, int32_t min, int32_t value, int32_t max)
{
    int slid = (int)value;
    nk_layout_row_template_begin(&nk, ROW);
    nk_layout_row_template_push_static(&nk, PROPERTY_NAME_WIDTH);
    nk_layout_row_template_push_dynamic(&nk);
    nk_layout_row_template_push_static(&nk, 28);
    nk_layout_row_template_end(&nk);
    nk_label(&nk, name, NK_TEXT_LEFT);
    nk_slider_int(&nk, (int)min, &slid, (int)max, 1);
    nk_labelf(&nk, NK_TEXT_RIGHT, "%d", slid);
    return (int32_t)slid;
}

// A property's line of a list to choose from: value is the choice's index.
static void edit_choice(const char* name, const char* const* choices, uint32_t count, uint8_t* value)
{
    property_row(name, 1);
    nk_style_push_vec2(&nk, &nk.style.combo.content_padding, nk_vec2(4, 1));     // for the row's height
    const bool open = nk_combo_begin_label(&nk, *value < count ? choices[*value] : "unknown", list_size());
    nk_style_pop_vec2(&nk);
    if (!open) { return; }
    nk_layout_row_dynamic(&nk, ROW, 1);
    for (uint32_t i = 0; i < count; ++i)
    {
        if (nk_combo_item_label(&nk, choices[i], NK_TEXT_LEFT)) { *value = (uint8_t)i; }
    }
    nk_combo_end(&nk);
}

// A checkbox for a flag, ticked while the flag is set, or with inverted while it isn't.
static void edit_flag(const char* label, uint8_t* flags, uint8_t flag, bool inverted)
{
    nk_bool ticked = ((*flags & flag) != 0) != inverted;
    nk_checkbox_label(&nk, label, &ticked);
    *flags = (uint8_t)((ticked != 0) != inverted ? *flags | flag : *flags & ~flag);
}

// A property's line of a colour: a swatch that opens a picker. other is whether what it colours was
// just chosen.
static void edit_color(const char* name, sr_3d_color_t* color, color_edit_t* edit, bool other)
{
    // An animation can have changed it since the last frame.
    if (other || color->r != edit->color.r || color->g != edit->color.g || color->b != edit->color.b)
    {
        sr_fixed_t intensity = SR_FIXED_1;
        if (color->r > intensity) { intensity = color->r; }
        if (color->g > intensity) { intensity = color->g; }
        if (color->b > intensity) { intensity = color->b; }
        edit->intensity = intensity;
        edit->picked = nk_color_cf(nk_rgb((int)((int64_t)color->r * 255 / intensity), (int)((int64_t)color->g * 255 / intensity),
            (int)((int64_t)color->b * 255 / intensity)));
    }
    property_row(name, 1);
    const struct nk_color was = nk_rgb_cf(edit->picked);
    nk_style_push_vec2(&nk, &nk.style.combo.content_padding, nk_vec2(4, 1));     // a taller swatch
    const bool open = nk_combo_begin_color(&nk, was, nk_vec2(220, 190));
    nk_style_pop_vec2(&nk);
    if (open)
    {
        nk_layout_row_dynamic(&nk, 150, 1);
        nk_backbuffer_name_widget(&nk, "Color picker");
        edit->picked = nk_color_picker(&nk, edit->picked, NK_RGB);
        const struct nk_color picked = nk_rgb_cf(edit->picked);
        nk_layout_row_dynamic(&nk, ROW, 1);
        nk_labelf(&nk, NK_TEXT_LEFT, "%u, %u, %u", (unsigned)picked.r, (unsigned)picked.g, (unsigned)picked.b);
        if (picked.r != was.r || picked.g != was.g || picked.b != was.b)
        {
            color->r = (sr_fixed_t)((int64_t)edit->intensity * picked.r / 255);
            color->g = (sr_fixed_t)((int64_t)edit->intensity * picked.g / 255);
            color->b = (sr_fixed_t)((int64_t)edit->intensity * picked.b / 255);
        }
        nk_combo_end(&nk);
    }
    edit->color = *color;
    property_fixed("Intensity", edit->intensity);   // Even at 1, so that nothing below moves as an animation changes it.
}

static bool mesh_has_material(const sr_3d_mesh_t* mesh, const sr_3d_material_t* material)
{
    for (uint32_t i = 0; i < mesh->submeshes_count; ++i)
    {
        if (mesh->submeshes[i].material == material) { return true; }
    }
    return false;
}

// Whether every mesh of the pack with a material has normals, which smooth lighting needs.
static bool material_has_normals(const sr_3d_material_t* material)
{
    for (uint32_t i = 0; i < pack_meshes.count; ++i)
    {
        const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)pack_meshes.items[i];
        if (mesh->normals == NULL && mesh_has_material(mesh, material)) { return false; }
    }
    return true;
}

static bool power_of_two(uint32_t value)
{
    return (value & (value - 1)) == 0;
}

// A picture of a material's texture, width by height pixels, as its scale, offset and wrap place it on
// a square whose texture coordinates go from 0 to 1. It lasts until the next call.
static const sr_backbuffer_t* placed_texture(const sr_3d_material_t* material, int32_t width, int32_t height)
{
    static sr_pixel_t pixels[TEXTURE_PICTURE_SIZE * TEXTURE_PICTURE_SIZE];
    // Drawn at the top left of a pixmap of the z-buffer's size, of which the picture is a part.
    static sr_backbuffer_t canvas = { .buffer = (uint8_t*)pixels, .width = TEXTURE_PICTURE_SIZE, .height = TEXTURE_PICTURE_SIZE,
        .pitch = TEXTURE_PICTURE_SIZE * sizeof(sr_pixel_t), .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external) };
    static sr_backbuffer_t picture;
    static const int16_t positions[] = { -32767, 32767, 0, -32767, -32767, 0, 32767, 32767, 0, 32767, -32767, 0 };
    static const uint16_t texcoords[] = { 0, 0, 0, 65535, 65535, 0, 65535, 65535 };
    static const uint16_t strip[] = { 0, 1, 2, 3 };
    static const uint16_t strip_lengths[] = { 4 };
    assert(width <= TEXTURE_PICTURE_SIZE && height <= TEXTURE_PICTURE_SIZE);
    sr_scissor_reset(&canvas);
    const struct nk_color behind = nk.style.window.background;
    sr_clear(&canvas, sr_pack_pixel(behind.r, behind.g, behind.b));

    const sr_3d_material_t unlit = { .diffuse_map = material->diffuse_map, .texture_blend = SR_3D_TEXTURE_REPLACE,
        .texture_wrap = material->texture_wrap, .culling = SR_3D_CULL_NONE, .perspective = SR_3D_PERSPECTIVE_AFFINE,
        .compositing = SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF,
        .texcoord_scale = { material->texcoord_scale[0], material->texcoord_scale[1] },
        .texcoord_offset = { material->texcoord_offset[0], material->texcoord_offset[1] } };
    const sr_3d_submesh_t submesh = { .strips = strip, .strips_count = 4, .strip_lengths = strip_lengths, .strip_lengths_count = 1, .material = &unlit };
    const sr_3d_mesh_t square = { .positions = positions, .vertices_count = 4, .texcoords0 = texcoords, .submeshes = &submesh, .submeshes_count = 1,
        .color = { 255, 255, 255 } };
    sr_3d_camera_t view;
    sr_3d_transform_identity(&view.transform);
    view.transform.t[2] = SR_FIXED_1;
    view.half_width = SR_INT32_TO_FIXED(width) / 2;
    view.half_height = SR_INT32_TO_FIXED(height) / 2;
    sr_3d_orthographic_init(&view.projection, SR_INT32_TO_FIXED(2), SR_INT32_TO_FIXED(2), 0, SR_INT32_TO_FIXED(2));
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    const sr_3d_lighting_t lighting = { 0 };
    // The z-buffer is only for its allocator, which the drawing's scratch memory comes from.
    sr_3d_draw_mesh(&canvas, picture_z_buffer, &view, &lighting, &square, NULL, &model);
    picture = canvas;
    picture.width = (uint16_t)width;
    picture.height = (uint16_t)height;
    sr_scissor_reset(&picture);
    return &picture;
}

// Whether a material draws its texture other than as it is stored.
static bool places_texture(const sr_3d_material_t* material)
{
    for (int32_t i = 0; i < 2; ++i)
    {
        if (material->texcoord_offset[i] != 0 || (material->texcoord_scale[i] != 0 && material->texcoord_scale[i] != SR_FIXED_1)) { return true; }
    }
    return false;
}

// Starts the line of a picture of something w by h, its longer side longest pixels, indent from the left.
// The next widget is the picture, of the size returned.
static struct nk_vec2i picture_row(int32_t w, int32_t h, int32_t longest, int32_t indent)
{
    const int32_t longer = w > h ? w : h;
    const struct nk_vec2i size = { (short)clamp(w * longest / longer, 1, longest), (short)clamp(h * longest / longer, 1, longest) };
    nk_layout_row_template_begin(&nk, size.y);
    if (indent > 0) { nk_layout_row_template_push_static(&nk, (float)indent); }
    nk_layout_row_template_push_static(&nk, size.x);
    nk_layout_row_template_end(&nk);
    if (indent > 0) { nk_label(&nk, "", NK_TEXT_LEFT); }
    return size;
}

static void texture_size(const sr_backbuffer_t* map)
{
    property_row("Size", 1);
    nk_labelf(&nk, NK_TEXT_LEFT, "%u x %u%s", (unsigned)map->width, (unsigned)map->height,
        (map->type & sr_backbuffer_type_bitmap) != 0 ? ", bitmap" : (map->type & sr_backbuffer_type_alpha) != 0 ? ", alpha" :
        (map->type & sr_backbuffer_type_keyed) != 0 ? ", keyed" : "");
}

// Whether a texture is drawn with its mipmaps, to change, and how many levels it then has. Nothing
// for a bitmap, and only a size of powers of two can have them.
static void edit_mipmaps(const sr_backbuffer_t* map)
{
    if ((map->type & sr_backbuffer_type_pixmap) == 0) { return; }
    if (!power_of_two(map->width) || !power_of_two(map->height) || (map->width == 1 && map->height == 1))
    {
        property_text("Mipmaps", "none for its size");
        return;
    }
    property_row("Mipmaps", 1);
    char label[32] = "draw with";
    if (map->mipmaps_count != 0) { snprintf(label, sizeof(label), "draw with, %u levels", (unsigned)map->mipmaps_count); }
    nk_bool mipmapped = map->mipmaps_count != 0;
    if (nk_checkbox_label(&nk, label, &mipmapped)) { set_mipmapped((sr_backbuffer_t*)map, mipmapped); }
}

// A texture's size and kind, and a picture of it, its longer side longest pixels, indent from the left:
// as material places it, or as it is stored if that is NULL.
static void inspect_picture(const sr_backbuffer_t* map, const sr_3d_material_t* material, int32_t longest, int32_t indent)
{
    texture_size(map);
    const struct nk_vec2i size = picture_row(map->width, map->height, longest, indent);
    const sr_backbuffer_t* picture = material != NULL && places_texture(material) ? placed_texture(material, size.x, size.y) : map;
    nk_backbuffer_name_widget(&nk, NULL);
    nk_image(&nk, nk_image_ptr((void*)picture));
}

// A material's texture: what it is, a picture of it, and how it is drawn.
static void inspect_texture(sr_3d_material_t* material)
{
    static const char* const blends[] = { "modulate", "replace" };
    static const char* const perspectives[] = { "correct", "affine" };
    const sr_backbuffer_t* map = material->diffuse_map;
    if (map == NULL)
    {
        property_text("Texture", "none");
        return;
    }
    char name[96];
    texture_text(map, name, sizeof(name));
    property_text("Texture", name);
    inspect_picture(map, material, TEXTURE_PICTURE_SIZE, PROPERTY_NAME_WIDTH);
    edit_mipmaps(map);

    edit_choice("Tex. blend", blends, 2, &material->texture_blend);
    edit_choice("Persp.", perspectives, 2, &material->perspective);
    property_row("Repeat", 2);
    // Only a size that is a power of two repeats.
    if (power_of_two(map->width)) { edit_flag("U", &material->texture_wrap, SR_3D_TEXTURE_REPEAT_U, false); }
    else { nk_label(&nk, "U: clamped", NK_TEXT_LEFT); }
    if (power_of_two(map->height)) { edit_flag("V", &material->texture_wrap, SR_3D_TEXTURE_REPEAT_V, false); }
    else { nk_label(&nk, "V: clamped", NK_TEXT_LEFT); }

    // A scale of 0 stands for 1, so it is shown as 1, and one set to 0 is the smallest above it:
    // a drag then goes through 0 to the negative scales, which mirror.
    sr_fixed_t scale[2];
    for (int32_t i = 0; i < 2; ++i) { scale[i] = material->texcoord_scale[i] != 0 ? material->texcoord_scale[i] : SR_FIXED_1; }
    if (edit_vector("Scale", FIELD_TEXCOORD_SCALE, scale, 2, 10, 100000))
    {
        for (int32_t i = 0; i < 2; ++i) { material->texcoord_scale[i] = scale[i] != 0 ? scale[i] : 1; }
    }
    edit_vector("Offset", FIELD_TEXCOORD_OFFSET, material->texcoord_offset, 2, 10, 100000);
}

// A material's blending. Only adding is a setting of its own: without it, a transparency or a
// texture's alpha decides, and the first choice says which way.
static void edit_blending(sr_3d_material_t* material)
{
    sr_3d_material_t inferred = *material;
    inferred.compositing &= (uint8_t)~SR_3D_BLEND_ADD;
    const char* const blendings[] = { sr_3d_material_blends(&inferred) ? "alpha" : "opaque", "additive" };
    uint8_t blending = (material->compositing & SR_3D_BLEND_ADD) != 0 ? 1 : 0;
    edit_choice("Blending", blendings, 2, &blending);
    material->compositing = (uint8_t)(inferred.compositing | (blending != 0 ? SR_3D_BLEND_ADD : 0));
}

// The material open in the inspector, a property a line, in three groups: one of the pack's, or a node's
// own copy of shared, which is otherwise the same one. opened is whether it was just opened.
static void inspect_material(const sr_3d_material_t* material, const sr_3d_material_t* shared, bool opened)
{
    static const char* const cullings[] = { "back", "front", "none" };
    static const char* const shadings[] = { "smooth", "flat" };
    edit_value_t before;
    memcpy(&before.material, material, sizeof(before.material));
    edit_value_t after = before;
    sr_3d_material_t* edited = &after.material;

    group_title("Material");
    // Written only when it is slid, as the pack's may be between two steps.
    const int32_t percent = (int32_t)(((int64_t)edited->transparency * 100 + SR_FIXED_1 / 2) / SR_FIXED_1);
    const int32_t new_percent = edit_slider("Transp. %", 0, percent, 100);
    if (new_percent != percent) { edited->transparency = SR_INT32_TO_FIXED(new_percent) / 100; }
    edit_color("Emissive", &edited->emissive, &material_colors[0], opened);
    // A texture takes the diffuse colour's place.
    if (edited->diffuse_map == NULL) { edit_color("Diffuse", &edited->diffuse, &material_colors[1], opened); }
    edit_color("Specular", &edited->specular, &material_colors[2], opened);
    const int32_t shininess = (edited->shininess + SR_FIXED_1 / 2) / SR_FIXED_1;
    const int32_t new_shininess = edit_slider("Shininess", 0, shininess, 128);
    if (new_shininess != shininess) { edited->shininess = SR_INT32_TO_FIXED(new_shininess); }
    inspect_texture(edited);

    separator();
    group_title("Polygon");
    edit_choice("Culling", cullings, 3, &edited->culling);
    edit_choice("Shading", shadings, 2, &edited->shading);

    separator();
    group_title("Compositing");
    edit_blending(edited);
    property_row("Write", 2);
    edit_flag("colour", &edited->compositing, SR_3D_COLOR_WRITE_OFF, true);
    edit_flag("depth", &edited->compositing, SR_3D_DEPTH_WRITE_OFF, true);
    property_row("Test", 2);
    edit_flag("depth", &edited->compositing, SR_3D_DEPTH_TEST_OFF, true);
    nk_layout_row_dynamic(&nk, ROW, 1);
    nk_label(&nk, "Depth offset", NK_TEXT_LEFT);
    nk_layout_row_dynamic(&nk, ROW + 2, 4);
    edit_number("Factor", "Factor", NK_TEXT_LEFT, FIELD_OFFSET_FACTOR, &edited->depth_offset_factor, 100, 100000);
    edit_number("Units", "Units", NK_TEXT_LEFT, FIELD_OFFSET_UNITS, &edited->depth_offset_units, 100, 100000);
    edited->layer = (int8_t)edit_slider("Layer", -63, edited->layer, 63);

    // Without normals it can only be lit flat.
    const bool lit = (edited->compositing & SR_3D_COLOR_WRITE_OFF) == 0 && (edited->diffuse_map == NULL || edited->texture_blend != SR_3D_TEXTURE_REPLACE);
    if (lit && edited->shading == SR_3D_SHADE_SMOOTH && !material_has_normals(shared)) { edited->shading = SR_3D_SHADE_FLAT; }

    // A loaded pack's materials are structs of its own block, not the file's bytes, so they can be
    // written, as a node's own can, and nothing drawn with them is still to be drawn here.
    memcpy((void*)material, edited, sizeof(*edited));
    note_edit(material == shared ? EDIT_MATERIAL : EDIT_NODE_MATERIAL, (void*)material, &before, &after);
}

// The materials that a mesh node is drawn with, each a line whatever number of submeshes have it, with
// a swatch of its texture or its diffuse colour. A click opens one below them, or closes it. opened is
// whether one was just opened, or undone.
static void inspect_materials(sr_3d_world_node_handle_t handle, bool opened)
{
    const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)sr_3d_world_node(world, handle)->object;
    const sr_3d_material_t* inspected_shared = NULL;    // the mesh's, of the one open
    property_count("Submeshes", mesh->submeshes_count);
    for (uint32_t i = 0; i < mesh->submeshes_count; ++i)
    {
        const sr_3d_material_t* material = drawn_material(handle, i);
        const sr_3d_material_t* shared = mesh->submeshes[i].material;
        bool before = false;
        for (uint32_t j = 0; j < i; ++j) { before = before || drawn_material(handle, j) == material; }
        if (before) { continue; }
        uint32_t uses = 0;
        for (uint32_t j = i; j < mesh->submeshes_count; ++j) { uses += drawn_material(handle, j) == material ? 1u : 0u; }

        char text[160];
        if (material == NULL) { snprintf(text, sizeof(text), "no material, not drawn"); }
        else { material_text(shared, text, sizeof(text)); }
        const size_t length = strlen(text);
        if (uses > 1) { snprintf(text + length, sizeof(text) - length, " (x%u)", (unsigned)uses); }
        else if (material != shared) { snprintf(text + length, sizeof(text) - length, " (animated)"); }   // each has one submesh

        if (material == NULL)
        {
            nk_layout_row_dynamic(&nk, ROW, 1);
            nk_label(&nk, text, NK_TEXT_LEFT);
            continue;
        }
        nk_bool chosen = material == inspected_material;
        if (material_row(NULL, material, text, &chosen))
        {
            stop_typing();
            inspected_material = chosen ? material : NULL;
            opened = true;
        }
        if (material == inspected_material) { inspected_shared = shared; }
    }
    if (inspected_material != NULL)
    {
        separator();
        inspect_material(inspected_material, inspected_shared, opened);
    }
}

// How many vertices and triangles a mesh has, and after each what it holds for them.
static void inspect_geometry(const sr_3d_mesh_t* mesh)
{
    const char* const held[3] = { mesh->normals != NULL ? "Normals" : NULL, mesh->texcoords0 != NULL ? "UV0" : NULL, mesh->vertex_colors != NULL ? "Color" : NULL };
    char attributes[32] = "";
    size_t length = 0;
    for (uint32_t i = 0; i < 3; ++i)
    {
        if (held[i] == NULL) { continue; }
        length += (size_t)snprintf(attributes + length, sizeof(attributes) - length, "%s%s", length == 0 ? " (" : ", ", held[i]);
    }
    property_row("Vertices", 1);
    nk_labelf(&nk, NK_TEXT_LEFT, "%u%s%s", (unsigned)mesh->vertices_count, attributes, length > 0 ? ")" : "");

    // Those with a vertex twice only join the parts of a strip.
    uint32_t triangles = 0;
    bool colors = false;
    for (uint32_t i = 0; i < mesh->submeshes_count; ++i)
    {
        const sr_3d_submesh_t* submesh = &mesh->submeshes[i];
        const uint16_t* strip = submesh->strips;
        colors = colors || submesh->triangle_colors != NULL;
        for (uint32_t j = 0; j < submesh->strip_lengths_count; ++j)
        {
            for (uint32_t k = 2; k < submesh->strip_lengths[j]; ++k)
            {
                triangles += strip[k - 2] != strip[k - 1] && strip[k - 1] != strip[k] && strip[k - 2] != strip[k] ? 1u : 0u;
            }
            strip += submesh->strip_lengths[j];
        }
    }
    property_row("Triangles", 1);
    nk_labelf(&nk, NK_TEXT_LEFT, "%u%s", (unsigned)triangles, colors ? " (Color)" : "");
}

// The width of a picture that fills the inspector's.
#define WIDE_PICTURE_SIZE (RIGHT_WIDTH - 40)

// A sprite sheet's frames: the one at *frame, a bitmap's in color, where its pixels are in the whole
// frame, then, unless it is all of it, the sheet's image with it outlined. The slider, or a click on
// another there, changes *frame.
static void inspect_frames(const sr_sprite_sheet_t* sheet, int32_t* frame, struct nk_color color)
{
    const int32_t count = sheet->count != 0 ? sheet->count : 1;
    const sr_backbuffer_t* image = sheet->image;
    if (count > 1) { *frame = edit_slider("Frame", 0, *frame, count - 1); }
    int16_t frame_w, frame_h;
    sr_sprite_sheet_frame_size(sheet, &frame_w, &frame_h);
    sr_sprite_frame_t rect = sr_sprite_sheet_frame(sheet, (uint32_t)*frame);
    property_row("Frame size", 1);
    nk_labelf(&nk, NK_TEXT_LEFT, "%d x %d", (int)frame_w, (int)frame_h);
    if (sheet->frames != NULL)
    {
        property_row("Its pixels", 1);
        nk_labelf(&nk, NK_TEXT_LEFT, "%d x %d at %d, %d", (int)rect.w, (int)rect.h, (int)rect.offset_x, (int)rect.offset_y);
    }
    const struct nk_vec2i whole = picture_row(frame_w, frame_h, TEXTURE_PICTURE_SIZE, PROPERTY_NAME_WIDTH);
    nk_backbuffer_name_widget(&nk, NULL);
    struct nk_rect picture;
    if (nk_widget(&picture, &nk) != NK_WIDGET_INVALID && rect.w > 0)
    {
        const struct nk_image pixels = frame_image(sheet, (uint32_t)*frame);
        const int32_t left = rect.offset_x * whole.x / frame_w, right = (rect.offset_x + rect.w) * whole.x / frame_w;
        const int32_t top = rect.offset_y * whole.y / frame_h, bottom = (rect.offset_y + rect.h) * whole.y / frame_h;
        nk_draw_image(nk_window_get_canvas(&nk), nk_rect(picture.x + (float)left, picture.y + (float)top, (float)(right - left), (float)(bottom - top)), &pixels, color);
    }

    separator();
    char name[96];
    texture_text(image, name, sizeof(name));
    property_text("Texture", name);
    texture_size(image);
    if (rect.w == image->width && rect.h == image->height) { return; }
    const struct nk_vec2i size = picture_row(image->width, image->height, WIDE_PICTURE_SIZE, 0);
    const struct nk_rect bounds = nk_widget_bounds(&nk);
    const bool clicked = nk_widget_is_mouse_clicked(&nk, NK_BUTTON_LEFT);
    nk_backbuffer_name_widget(&nk, "Sheet");
    nk_image_color(&nk, nk_image_ptr((void*)image), color);
    // A script calls the first frame "Sheet/0".
    for (int32_t i = 0; i < count; ++i)
    {
        char part[12];
        snprintf(part, sizeof(part), "%d", (int)i);
        const sr_sprite_frame_t other = sr_sprite_sheet_frame(sheet, (uint32_t)i);
        nk_backbuffer_name_part(&nk, part, nk_rect(bounds.x + (float)(other.x * size.x / image->width), bounds.y + (float)(other.y * size.y / image->height),
            (float)(other.w * size.x / image->width), (float)(other.h * size.y / image->height)));
    }
    if (clicked)
    {
        const int32_t image_x = ((int32_t)nk.input.mouse.pos.x - (int32_t)bounds.x) * image->width / size.x;
        const int32_t image_y = ((int32_t)nk.input.mouse.pos.y - (int32_t)bounds.y) * image->height / size.y;
        for (int32_t i = 0; i < count; ++i)
        {
            const sr_sprite_frame_t other = sr_sprite_sheet_frame(sheet, (uint32_t)i);
            if (image_x >= other.x && image_x < other.x + other.w && image_y >= other.y && image_y < other.y + other.h)
            {
                *frame = i;
                break;
            }
        }
        rect = sr_sprite_sheet_frame(sheet, (uint32_t)*frame);
    }
    if (rect.w <= 0) { return; }
    const int32_t left = rect.x * size.x / image->width, right = (rect.x + rect.w) * size.x / image->width;
    const int32_t top = rect.y * size.y / image->height, bottom = (rect.y + rect.h) * size.y / image->height;
    nk_stroke_rect(nk_window_get_canvas(&nk), nk_rect(bounds.x + (float)left, bounds.y + (float)top, (float)(right - left), (float)(bottom - top)),
        0, 1, nk_rgb(255, 102, 0));
}

// A sprite's properties, and its sheet's frames, of which *frame is shown.
static void inspect_sprite(const sr_3d_sprite_t* sprite, int32_t* frame)
{
    char text[96];
    sheet_text(sprite->sheet, text, sizeof(text));
    property_text("Sheet", text);
    if (sprite->size[0] == 0 && sprite->size[1] == 0) { property_text("Size", "its pixels', at any distance"); }
    else
    {
        char width[FIELD_TEXT_MAX], height[FIELD_TEXT_MAX];
        decimal_text(to_thousandths(sprite->size[0]), width, sizeof(width));
        decimal_text(to_thousandths(sprite->size[1]), height, sizeof(height));
        snprintf(text, sizeof(text), "%s x %s", width, height);
        property_text("Size", text);
    }
    property_text("Anchor", sprite->anchor == SR_3D_SPRITE_BOTTOM ? "bottom" : "center");
    property_text("Blending", (sprite->compositing & SR_3D_BLEND_ADD) != 0 ? "additive" :
        (sprite->sheet->image->type & sr_backbuffer_type_alpha) != 0 ? "alpha" : "opaque");
    const bool tests = (sprite->compositing & SR_3D_DEPTH_TEST_OFF) == 0;
    const bool writes = (sprite->compositing & SR_3D_DEPTH_WRITE_OFF) == 0;
    property_text("Depth", tests && writes ? "test and write" : tests ? "test" : writes ? "write" : "neither");
    property_row("Layer", 1);
    nk_labelf(&nk, NK_TEXT_LEFT, "%d", (int)sprite->layer);
    separator();
    uint8_t r, g, b;
    sr_unpack_pixel(sprite->color, &r, &g, &b);
    inspect_frames(sprite->sheet, frame, nk_rgb(r, g, b));
}

// A line of characters in a font of the pack's.
static void font_line(const struct nk_user_font* held, const char* text, int32_t length)
{
    nk_layout_row_dynamic(&nk, held->height, 1);
    struct nk_rect bounds;
    nk_backbuffer_name_widget(&nk, NULL);
    if (nk_widget(&bounds, &nk) == NK_WIDGET_INVALID) { return; }
    // Text wider than its rect would be cut as if it were UTF-8.
    const float width = held->width(held->userdata, held->height, text, (int)length);
    if (width > bounds.w) { bounds.w = width; }
    nk_draw_text(nk_window_get_canvas(&nk), bounds, text, (int)length, held, nk.style.window.background, nk.style.text.color);
}

// What a font is, and every character that it draws.
static void inspect_font(const sr_font_t* held)
{
    static const char* const formats[] = { "pixmap", "bitmap", "bits of each glyph" };
    char text[160];
    property_text("Images", formats[held->format]);
    if (font_image(held) != NULL)
    {
        texture_text(font_image(held), text, sizeof(text));
        property_text("Texture", text);
    }
    property_row("Characters", 1);
    nk_labelf(&nk, NK_TEXT_LEFT, "%u to %u", (unsigned)held->first, (unsigned)held->last);
    property_count("Line", held->y_advance);
    property_count("Baseline", held->baseline);
    separator();

    // Nuklear's commands point to it until they are drawn.
    static struct nk_user_font user_font;
    nk_backbuffer_font(&user_font, held);
    int32_t length = 0, width = 0;
    for (int32_t c = held->first; c <= held->last; ++c)
    {
        const sr_glyph_t* glyph = &held->glyphs[c - held->first];
        if (c == '\n' || glyph->width == 0 || glyph->height == 0) { continue; }
        if (length > 0 && (width + glyph->x_advance > WIDE_PICTURE_SIZE || length == (int32_t)sizeof(text)))
        {
            font_line(&user_font, text, length);
            length = width = 0;
        }
        text[length++] = (char)c;
        width += glyph->x_advance;
    }
    if (length > 0) { font_line(&user_font, text, length); }
}

// A clip that nothing in the pack plays.
static void inspect_clip(const sr_3d_animation_clip_t* clip)
{
    property_text("Played by", "nothing in the pack");
    property_count("Key frames", clip->frames_count);
    if (clip->frame_times != NULL) { property_text("Rate", "each at its own time"); }
    else { property_fixed("Rate", clip->frames_per_second); }
    property_fixed("Seconds", clip_duration(clip));
    property_text("Loops", clip->loops ? "yes" : "no");
}

// What is chosen in the pack's lists, and how many of the pack's other assets have it.
static void inspect_chosen_asset(bool opened)
{
    char name[160];
    uint32_t uses = 0;
    switch (inspected_asset_type)
    {
    case SR_ASSETS_TYPE_MATERIAL:
    {
        const sr_3d_material_t* material = (const sr_3d_material_t*)inspected_asset;
        for (uint32_t i = 0; i < pack_meshes.count; ++i) { uses += mesh_has_material((const sr_3d_mesh_t*)pack_meshes.items[i], material) ? 1u : 0u; }
        material_text(material, name, sizeof(name));
        property_text("Name", name);
        property_count("Meshes", uses);
        separator();
        inspect_material(material, material, opened);
        break;
    }
    case SR_ASSETS_TYPE_TEXTURE:
    {
        const sr_backbuffer_t* texture = (const sr_backbuffer_t*)inspected_asset;
        uint32_t sheets = 0, fonts = 0;
        for (uint32_t i = 0; i < pack_materials.count; ++i) { uses += ((const sr_3d_material_t*)pack_materials.items[i])->diffuse_map == texture ? 1u : 0u; }
        for (uint32_t i = 0; i < pack_sheets.count; ++i) { sheets += ((const sr_sprite_sheet_t*)pack_sheets.items[i])->image == texture ? 1u : 0u; }
        for (uint32_t i = 0; i < pack_fonts.count; ++i) { fonts += font_image((const sr_font_t*)pack_fonts.items[i]) == texture ? 1u : 0u; }
        texture_text(texture, name, sizeof(name));
        property_text("Name", name);
        property_text("Kind", "texture");
        property_count("Materials", uses);
        if (sheets > 0) { property_count("Sheets", sheets); }
        if (fonts > 0) { property_count("Fonts", fonts); }
        edit_mipmaps(texture);
        if (texture->mipmaps_count == 0) { inspected_level = 0; }
        else
        {
            if (inspected_level > texture->mipmaps_count) { inspected_level = texture->mipmaps_count; }
            inspected_level = edit_slider("Level", 0, inspected_level, texture->mipmaps_count);
        }
        if (inspected_level == 0) { inspect_picture(texture, NULL, WIDE_PICTURE_SIZE, 0); }
        else
        {
            // Each at an address of its own, by which the UI tells one picture from another.
            static sr_backbuffer_t levels[16];
            levels[inspected_level] = sr_pixmap_mipmap(texture, (uint8_t)inspected_level);
            inspect_picture(&levels[inspected_level], NULL, WIDE_PICTURE_SIZE, 0);
        }
        break;
    }
    case SR_ASSETS_TYPE_SPRITE:
        sprite_text((const sr_3d_sprite_t*)inspected_asset, name, sizeof(name));
        property_text("Name", name);
        property_text("Kind", "sprite");
        inspect_sprite((const sr_3d_sprite_t*)inspected_asset, &inspected_frame);
        break;
    case SR_ASSETS_TYPE_SHEET:
    {
        const sr_sprite_sheet_t* sheet = (const sr_sprite_sheet_t*)inspected_asset;
        for (uint32_t i = 0; i < pack_sprites.count; ++i) { uses += ((const sr_3d_sprite_t*)pack_sprites.items[i])->sheet == sheet ? 1u : 0u; }
        sheet_text(sheet, name, sizeof(name));
        property_text("Name", name);
        property_text("Kind", "sprite sheet");
        property_count("Sprites", uses);
        property_count("Frames", sheet->count != 0 ? sheet->count : 1);
        inspect_frames(sheet, &inspected_frame, nk_rgb(255, 255, 255));
        break;
    }
    case SR_ASSETS_TYPE_FONT:
        id_text(asset_id(SR_ASSETS_TYPE_FONT, inspected_asset), name, sizeof(name));
        property_text("Name", name);
        property_text("Kind", "font");
        inspect_font((const sr_font_t*)inspected_asset);
        break;
    case SR_ASSETS_TYPE_CLIP:
        pack_clip_text((const sr_3d_animation_clip_t*)inspected_asset, name, sizeof(name));
        property_text("Name", name);
        property_text("Kind", "clip");
        inspect_clip((const sr_3d_animation_clip_t*)inspected_asset);
        break;
    default:
        break;
    }
}

// What a node holds, a property a line. other is whether it was just chosen.
static void inspect_object(const sr_3d_world_node_t* node, bool other)
{
    switch (node->kind)
    {
    case SR_3D_NODE_KIND_GROUP:
        property_text("Kind", "group");
        break;
    case SR_3D_NODE_KIND_MESH:
    {
        const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)node->object;
        const uint32_t id = asset_id(SR_ASSETS_TYPE_MESH, mesh);
        char name[96];
        if (id != 0) { id_text(id, name, sizeof(name)); } else { snprintf(name, sizeof(name), "its own"); }
        property_text("Kind", "mesh");
        property_text("Mesh", name);
        inspect_geometry(mesh);
        if (mesh->skin != NULL)
        {
            property_count("Bones", mesh->skin->bones_count);
            property_count("Clips", mesh->clips_count);
        }
        break;
    }
    case SR_3D_NODE_KIND_SPRITE:
    {
        char name[96];
        sprite_text((const sr_3d_sprite_t*)node->object, name, sizeof(name));
        property_text("Kind", "sprite");
        property_text("Sprite", name);
        break;
    }
    case SR_3D_NODE_KIND_CAMERA:
    {
        const sr_3d_node_camera_t* held = (const sr_3d_node_camera_t*)node->object;
        property_text("Kind", "camera");
        property_fixed(held->type == 0 ? "FOV" : "Height", held->fovy);
        property_fixed("Near", held->near);
        property_fixed("Far", held->far);
        break;
    }
    case SR_3D_NODE_KIND_LIGHT:
    {
        static const char* const types[] = { "ambient light", "directional light", "omni light", "spot light" };
        // One of its own: the pack's is read-only.
        sr_3d_node_light_t* held = sr_3d_world_node_unshare_light(world, selected);
        if (held == NULL) { break; }
        property_text("Kind", held->type < 4 ? types[held->type] : "unknown light");
        sr_3d_color_t* color = &held->color;
        edit_value_t before, after;
        before.light = *color;
        edit_color("Colour", color, &light_color, other);
        after.light = *color;
        note_edit(EDIT_LIGHT, color, &before, &after);
        break;
    }
    case SR_3D_NODE_KIND_PARTICLES:
    {
        const sr_3d_particles_t* system = sr_3d_world_node_particles(world, selected);
        char name[96];
        sprite_text(system->emitter.sprite, name, sizeof(name));
        property_text("Kind", "particles");
        property_text("Sprite", name);
        property_fixed("Rate", system->emitter.rate);
        property_fixed("Lifetime", system->emitter.lifetime);
        property_count("Alive", system->count);
        property_count("Capacity", system->capacity);
        break;
    }
    default:
        break;
    }
}

// With the timeline, whose values a bone's are.
static void inspect_bones(sr_3d_world_node_handle_t handle);

static void inspector_window(void)
{
    const bool open = window_begin(WINDOW_INSPECTOR);
    if (open)
    {
        // What was being typed was the last node's, or has been undone.
        const bool undone = undo_steps != 0;
        const sr_3d_material_t* undone_material = undo_or_redo();
        if (selected != SR_3D_WORLD_NODE_NONE) { inspected_asset = NULL; }
        const bool other = inspected != selected || undone || inspected_asset_opened;
        inspected_asset_opened = false;
        if (other) { stop_typing(); }
        if (inspected != selected)
        {
            inspected_material = NULL;
            inspected_bone = -1;
        }
        inspected = selected;
        if (undone_material != NULL) { inspected_material = undone_material; }
        sr_3d_world_node_t* node = world != NULL ? sr_3d_world_node(world, selected) : NULL;
        if (inspected_asset != NULL) { inspect_chosen_asset(other); }
        else if (node == NULL)
        {
            nk_layout_row_dynamic(&nk, ROW * 3, 1);
            nk_label_wrap(&nk, "Choose a node in the hierarchy, or click one in the world.");
        }
        else
        {
            char text[96];
            node_text(selected, text, sizeof(text));
            property_text("Name", text);
            property_row("Id", 1);
            nk_labelf(&nk, NK_TEXT_LEFT, "0x%08x", (unsigned)node->id);
            property_row("Scope", 1);
            nk_labelf(&nk, NK_TEXT_LEFT, "0x%08x", (unsigned)node->scope);
            if (node->bone != SR_3D_WORLD_NODE_NO_BONE) { property_count("On bone", node->bone); }
            inspect_object(node, other);

            separator();
            edit_value_t before, after;
            node_value(node, &before);
            // A drag moves it further the larger what is framed.
            const int32_t move = to_thousandths(radius) / 256;
            edit_vector("Position", FIELD_POSITION, node->placement.position, 3, move > 0 ? move : 1, POSITION_LIMIT);
            sr_3d_quaternion_t* rotation = &node->placement.rotation;
            if (other || memcmp(rotation, &angles_rotation, sizeof(angles_rotation)) != 0)
            {
                // To hundredths, about what a quaternion made from sr_maths_trig() is good to.
                rotation_to_angles(rotation, angles);
                for (int32_t k = 0; k < 3; ++k)
                {
                    const int32_t thousandths = to_thousandths(angles[k]);
                    angles[k] = from_thousandths((thousandths + (thousandths < 0 ? -5 : 5)) / 10 * 10);
                }
                angles_rotation = *rotation;
            }
            if (edit_vector("Rotation", FIELD_ROTATION, angles, 3, 1000, 360000))
            {
                rotation_from_angles(rotation, angles);
                angles_rotation = *rotation;
            }
            sr_fixed_t scale[3];
            memcpy(scale, node->placement.scale, sizeof(scale));
            edit_vector("Scale", FIELD_SCALE, scale, 3, 10, 100000);
            for (int32_t k = 0; k < 3; ++k)
            {
                if (scale[k] != 0) { node->placement.scale[k] = scale[k]; }   // none 0
            }

            separator();
            nk_bool visible = node->visible;
            nk_bool pickable = node->pickable;
            property_row("Visible", 1);
            nk_checkbox_label(&nk, "", &visible);
            property_row("Pickable", 1);
            nk_checkbox_label(&nk, "", &pickable);
            node->visible = visible;
            node->pickable = pickable;
            // A light's or a camera's own fades only what is under it.
            if ((node->kind != SR_3D_NODE_KIND_LIGHT && node->kind != SR_3D_NODE_KIND_CAMERA) || node->first_child != SR_3D_WORLD_NODE_NONE)
            {
                node->fade = (uint8_t)edit_slider("Fade", 0, node->fade, 255);
            }
            node_value(node, &after);
            note_edit(EDIT_NODE, NULL, &before, &after);

            if (node->kind == SR_3D_NODE_KIND_MESH)
            {
                separator();
                if (((const sr_3d_mesh_t*)node->object)->skin != NULL)
                {
                    inspect_bones(selected);
                    separator();
                }
                inspect_materials(selected, other);
            }
            else if (node->kind == SR_3D_NODE_KIND_SPRITE)
            {
                separator();
                int32_t frame = node->frame;
                node_value(node, &before);
                inspect_sprite((const sr_3d_sprite_t*)node->object, &frame);
                node->frame = (uint16_t)frame;
                node_value(node, &after);
                note_edit(EDIT_NODE, NULL, &before, &after);
            }
        }
    }
    if (!nk_input_is_mouse_down(&nk.input, NK_BUTTON_LEFT) && typing_field() < 0) { edit_open = false; }
    window_end(WINDOW_INSPECTOR, open);
}

// ---------------------------------------------------------------------------------------------
// The animation's key frames

// What an animation's channels change of a node, of a submesh's material
// (SR_3D_NODE_CHANNEL_EMISSIVE to SR_3D_NODE_CHANNEL_TEXCOORD_OFFSET), or of the light, camera or
// particles that a node holds: what each is called, how many values a key frame has for it, and what they
// are called.
#define PROPERTIES_COUNT (SR_3D_NODE_CHANNEL_PARTICLES_SCALES + 1)
static const char* const property_names[PROPERTIES_COUNT] = { "position", "rotation", "scale", "visible", "fade", "frame", "pickable",
    "emissive", "diffuse", "specular", "shininess", "transparency", "tex. scale", "tex. offset", "colour", "FOV", "near, far", "rate", "velocity", "birth, death" };
static const uint8_t property_sizes[PROPERTIES_COUNT] = { 3, 4, 3, 1, 1, 1, 1, 3, 3, 3, 1, 1, 2, 2, 3, 1, 2, 1, 3, 2 };
static const char property_letters[PROPERTIES_COUNT][4] = { "xyz", "xyz", "xyz", "", "", "", "", "rgb", "rgb", "rgb", "", "", "uv", "uv", "rgb", "", "nf", "", "xyz", "bd" };

// Those that a key frame always holds until the next, as bits: the rest are blended from one to the
// next, unless their channel is stepped (track_t::held has both).
#define PROPERTIES_HELD (1u << SR_3D_NODE_CHANNEL_VISIBLE | 1u << SR_3D_NODE_CHANNEL_FRAME | 1u << SR_3D_NODE_CHANNEL_PICKABLE)

// track_t::submesh of a node's own properties, and of a bone's.
#define TRACK_NO_SUBMESH 0xff

// A line of the timeline: a node or a submesh's material that one of the animations changes, or a
// bone of a skin that they pose.
struct track_t
{
    const sr_3d_animation_clip_t* clips;        // its own, which the animator's index
    const sr_3d_prefab_animation_t* animation;  // the one that changes the node or material, or NULL for a bone
    const sr_3d_mesh_t* mesh;                   // a bone's
    sr_3d_world_node_handle_t node;             // the node, or the one with the submesh's or bone's mesh
    uint8_t bone;
    uint8_t submesh;                            // the material's, or TRACK_NO_SUBMESH
    uint32_t properties;                        // a bit for each that changes
    uint32_t held;                              // a bit for each that a key frame holds until the next
    uint16_t offsets[PROPERTIES_COUNT];         // where a node's are among a key frame's values
};

// A bone's track, for the timeline or to sample at any pose of its mesh.
static track_t bone_track(const sr_3d_mesh_t* mesh, sr_3d_world_node_handle_t node, uint32_t bone)
{
    return (track_t){ .clips = mesh->clips, .mesh = mesh, .node = node, .bone = (uint8_t)bone, .submesh = TRACK_NO_SUBMESH,
        .properties = 1u << SR_3D_NODE_CHANNEL_TRANSLATION | 1u << SR_3D_NODE_CHANNEL_ROTATION | 1u << SR_3D_NODE_CHANNEL_SCALE };
}

// Finds the tracks of the animations played on a node, unless they are the ones found last.
static void find_tracks(sr_3d_world_node_handle_t node)
{
    if (tracks_node == node) { return; }
    forget_tracks();
    tracks_node = node;
    track_chosen = -1;
    tracks_selected = SR_3D_WORLD_NODE_NONE;
    tracks_scroll_x = 0;
    tracks_scroll_y = 0;

    const sr_3d_prefab_t* prefab = &shown_prefab;
    size_t most = 0;
    for (uint32_t a = 0; a < prefab->animations_count; ++a) { most += prefab->animations[a].channels_count; }
    for (uint32_t n = 1; n < prefab->nodes_count; ++n)
    {
        const sr_3d_node_t* from = &prefab->nodes[n];
        if ((from->flags & SR_3D_NODE_SKIN_POSED_BY_ANIMATION) != 0) { most += prefab->meshes[from->object]->skin->bones_count; }
    }
    if (most == 0) { return; }
    tracks = (track_t*)display->allocator.allocate(display->allocator.data, most * sizeof(*tracks));
    if (tracks == NULL) { return; }

    for (uint32_t a = 0; a < prefab->animations_count; ++a)
    {
        const sr_3d_prefab_animation_t* animation = &prefab->animations[a];
        if (animation->clips_count == 0 || shown_node(animation->node) != node) { continue; }
        const int32_t first = tracks_count;
        uint32_t offset = 0;
        for (uint32_t c = 0; c < animation->channels_count; ++c)
        {
            const sr_3d_node_channel_t* channel = &animation->channels[c];
            const sr_3d_world_node_handle_t changed = shown_node(channel->node);
            const uint32_t property = channel->property & ~(uint32_t)SR_3D_NODE_CHANNEL_STEPPED;
            const bool material = property >= SR_3D_NODE_CHANNEL_EMISSIVE && property <= SR_3D_NODE_CHANNEL_TEXCOORD_OFFSET;
            const uint8_t submesh = material ? channel->submesh : TRACK_NO_SUBMESH;
            int32_t t = first;
            while (t < tracks_count && (tracks[t].node != changed || tracks[t].submesh != submesh)) { ++t; }
            if (t == tracks_count)
            {
                tracks[t] = (track_t){ .clips = animation->clips, .animation = animation, .node = changed, .submesh = submesh, .held = PROPERTIES_HELD };
                ++tracks_count;
            }
            tracks[t].properties |= 1u << property;
            if (property != channel->property) { tracks[t].held |= 1u << property; }
            tracks[t].offsets[property] = (uint16_t)offset;
            offset += property_sizes[property];
        }
    }
    for (uint32_t n = 1; n < prefab->nodes_count; ++n)
    {
        const sr_3d_node_t* from = &prefab->nodes[n];
        if ((from->flags & SR_3D_NODE_SKIN_POSED_BY_ANIMATION) == 0 || shown_node(prefab->animations[from->animation].node) != node) { continue; }
        const sr_3d_mesh_t* mesh = prefab->meshes[from->object];
        for (uint32_t b = 0; b < mesh->skin->bones_count; ++b)
        {
            tracks[tracks_count++] = bone_track(mesh, shown_node(n), b);
        }
    }
}

// The values that a key frame has for one of a track's properties, a bone's as a node's would be.
static void track_key(const track_t* track, uint32_t property, uint32_t frame, int32_t values[4])
{
    const uint32_t size = property_sizes[property];
    if (track->animation != NULL)
    {
        const int32_t* key = track->animation->frames + (size_t)frame * track->animation->values_count + track->offsets[property];
        for (uint32_t k = 0; k < size; ++k) { values[k] = key[k]; }
        return;
    }
    const sr_3d_skin_t* skin = track->mesh->skin;
    const int16_t* key = &skin->frames[((size_t)frame * skin->bones_count + track->bone) * SR_3D_SKIN_BONE_SIZE];
    for (uint32_t k = 0; k < size; ++k)
    {
        switch (property)
        {
        case SR_3D_NODE_CHANNEL_TRANSLATION:
            // Steps of 2^range / 2^15, with 16 more in both so that no shift is negative.
            values[k] = (int32_t)((int64_t)key[4 + k] * SR_FIXED_1 * ((int64_t)1 << (track->mesh->positions_range_log2 + 16)) / ((int64_t)1 << 31));
            break;
        case SR_3D_NODE_CHANNEL_ROTATION: values[k] = key[k] * (SR_3D_QUATERNION_ONE >> SR_3D_SKIN_ROTATION_SHIFT); break;
        default: values[k] = (int32_t)((int64_t)key[7] * SR_FIXED_1 / (1 << SR_3D_SKIN_SCALE_SHIFT)); break;
        }
    }
}

// Whether a key frame's values for some of a track's properties, given as bits, differ from another's.
static bool track_changes(const track_t* track, uint32_t properties, uint32_t frame, uint32_t other)
{
    for (uint32_t p = 0; p < PROPERTIES_COUNT; ++p)
    {
        if ((track->properties & properties & 1u << p) == 0) { continue; }
        int32_t a[4], b[4];
        track_key(track, p, frame, a);
        track_key(track, p, other, b);
        if (memcmp(a, b, property_sizes[p] * sizeof(*a)) != 0) { return true; }
    }
    return false;
}

// An angle, whole turns added, within half a turn of another.
static sr_fixed_t nearest_turn(sr_fixed_t angle, sr_fixed_t to)
{
    const sr_fixed_t turn = SR_INT32_TO_FIXED(360);
    while (angle - to > turn / 2) { angle -= turn; }
    while (to - angle > turn / 2) { angle += turn; }
    return angle;
}

// One of a track's properties at a pose, as the inspector shows it: a rotation in degrees. near is
// where the curve was just before, or NULL: of the angles that make a rotation, those nearest it are
// given, so that a curve doesn't jump where they go past half a turn. Returns how many values.
static int32_t track_sample(const track_t* track, uint32_t property, const sr_3d_pose_t* pose, const sr_fixed_t* near, sr_fixed_t values[3])
{
    const bool held = (track->held >> property & 1) != 0;
    int32_t from[4], to[4];
    track_key(track, property, pose->frame, from);
    track_key(track, property, held ? pose->frame : pose->next_frame, to);
    if (property == SR_3D_NODE_CHANNEL_ROTATION)
    {
        const sr_3d_quaternion_t a = { from[0], from[1], from[2], from[3] };
        const sr_3d_quaternion_t b = { to[0], to[1], to[2], to[3] };
        sr_3d_quaternion_t rotation;
        sr_3d_quaternion_interpolate(&rotation, &a, &b, pose->blend);
        rotation_to_angles(&rotation, values);
        if (near == NULL) { return 3; }
        // The same rotation the other way over: half a turn about y and z, and x past straight up.
        const sr_fixed_t half = SR_INT32_TO_FIXED(180);
        sr_fixed_t other[3] = { half - values[0], values[1] + half, values[2] + half };
        int64_t apart = 0, other_apart = 0;
        for (int32_t k = 0; k < 3; ++k)
        {
            values[k] = nearest_turn(values[k], near[k]);
            other[k] = nearest_turn(other[k], near[k]);
            apart += values[k] > near[k] ? values[k] - near[k] : near[k] - values[k];
            other_apart += other[k] > near[k] ? other[k] - near[k] : near[k] - other[k];
        }
        if (other_apart < apart) { memcpy(values, other, sizeof(other)); }
        return 3;
    }
    const bool whole = (PROPERTIES_HELD >> property & 1) != 0 || property == SR_3D_NODE_CHANNEL_FADE;
    const int32_t size = property_sizes[property];
    for (int32_t k = 0; k < size; ++k)
    {
        const int64_t step = ((int64_t)to[k] - from[k]) * pose->blend;
        values[k] = (sr_fixed_t)(whole ? (int64_t)from[k] * SR_FIXED_1 + step : from[k] + step / SR_FIXED_1);
    }
    return size;
}

// The bones of a mesh's skin, each a line with the nodes that hang from it, and under the one chosen
// its transform in the node's pose.
static void inspect_bones(sr_3d_world_node_handle_t handle)
{
    const sr_3d_world_node_t* node = sr_3d_world_node(world, handle);
    const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)node->object;
    if (!nk_tree_state_push(&nk, NK_TREE_TAB, "Bones", &bones_list)) { return; }
    for (uint32_t b = 0; b < mesh->skin->bones_count; ++b)
    {
        char text[160];
        int32_t length = snprintf(text, sizeof(text), "bone %u", (unsigned)b);
        const char* before = ": ";
        for (sr_3d_world_node_handle_t child = node->first_child; child != SR_3D_WORLD_NODE_NONE; child = sr_3d_world_node(world, child)->next_sibling)
        {
            if (sr_3d_world_node(world, child)->bone != b || length >= (int32_t)sizeof(text)) { continue; }
            char name[96];
            node_text(child, name, sizeof(name));
            length += snprintf(text + length, sizeof(text) - (size_t)length, "%s%s", before, name);
            before = ", ";
        }
        nk_layout_row_dynamic(&nk, ROW, 1);
        nk_bool chosen = inspected_bone == (int32_t)b;
        if (nk_selectable_label(&nk, text, NK_TEXT_LEFT, &chosen))
        {
            inspected_bone = chosen ? (int32_t)b : -1;
            if (chosen) { tracks_selected = SR_3D_WORLD_NODE_NONE; }    // the timeline chooses again: its line
        }
        if (!chosen) { continue; }

        nk_layout_row_dynamic(&nk, ROW, 1);
        nk_label_colored(&nk, "From rest, in the mesh's space:", NK_TEXT_LEFT, GROUP_TITLE);
        static const char* const names[] = { "Position", "Rotation", "Scale" };
        static const uint32_t properties[] = { SR_3D_NODE_CHANNEL_TRANSLATION, SR_3D_NODE_CHANNEL_ROTATION, SR_3D_NODE_CHANNEL_SCALE };
        const track_t track = bone_track(mesh, handle, b);
        sr_3d_pose_t pose = node->pose;
        const sr_3d_world_node_handle_t by = animated_by(handle);
        const sr_3d_animator_t* animator = by != SR_3D_WORLD_NODE_NONE ? sr_3d_world_node_animator(world, by) : NULL;
        if (animator != NULL && animator->blend_duration == 0) { pose_at_key(&mesh->clips[animator->clip], &pose); }
        for (int32_t p = 0; p < 3; ++p)
        {
            sr_fixed_t values[3];
            track_sample(&track, properties[p], &pose, NULL, values);
            // One scale does for all three axes.
            const int32_t count = properties[p] == SR_3D_NODE_CHANNEL_SCALE ? 1 : 3;
            property_row(names[p], count);
            for (int32_t k = 0; k < count; ++k)
            {
                char value[24];
                decimal_text(to_thousandths(values[k]), value, sizeof(value));
                nk_label(&nk, value, NK_TEXT_LEFT);
            }
        }
    }
    nk_tree_pop(&nk);
}

// Whether a clip changes some of a track's properties, given as bits.
static bool track_moves(const track_t* track, uint32_t properties, const sr_3d_animation_clip_t* clip)
{
    for (uint32_t i = 1; i < clip->frames_count; ++i)
    {
        if (track_changes(track, properties, clip->first_frame + i - 1u, clip->first_frame + i)) { return true; }
    }
    return false;
}

// The first of a track's properties that a clip changes, or its first if the clip changes none.
static int32_t track_first_property(const track_t* track, const sr_3d_animation_clip_t* clip)
{
    int32_t first = -1;
    for (int32_t p = 0; p < PROPERTIES_COUNT; ++p)
    {
        if ((track->properties >> p & 1) == 0) { continue; }
        if (first < 0) { first = p; }
        if (track_moves(track, 1u << p, clip)) { return p; }
    }
    return first;
}

static void track_text(const track_t* track, bool whole, char* text, size_t size)
{
    char node[96];
    node_text(track->node, node, sizeof(node));
    if (track->submesh != TRACK_NO_SUBMESH)
    {
        // The number first, as a line has room for the start of the name alone.
        if (whole) { snprintf(text, size, "submesh %u of %s", (unsigned)track->submesh, node); }
        else { snprintf(text, size, "%u: %s", (unsigned)track->submesh, node); }
    }
    else if (track->animation != NULL) { snprintf(text, size, "%s", node); }
    else if (whole) { snprintf(text, size, "bone %u of %s", (unsigned)track->bone, node); }
    else { snprintf(text, size, "bone %u", (unsigned)track->bone); }
}

// Where the timeline's times are across the window: the ruler's, the tracks' and the graph's alike.
typedef struct
{
    int32_t x;
    int32_t width;
    sr_fixed_t duration;                // more than 0
} time_axis_t;

static int32_t time_x(const time_axis_t* axis, sr_fixed_t time)
{
    return axis->x + (int32_t)((int64_t)time * axis->width / axis->duration);
}

static void fill(int32_t x, int32_t y, int32_t w, int32_t h, struct nk_color color)
{
    nk_fill_rect(nk_window_get_canvas(&nk), nk_recti((int)x, (int)y, (int)w, (int)h), 0, color);
}

static void draw_text(int32_t x, int32_t y, int32_t w, const char* text, struct nk_color background, struct nk_color color)
{
    const struct nk_rect bounds = nk_recti((int)x, (int)y, (int)w, (int)nk_font.height);
    nk_draw_text(nk_window_get_canvas(&nk), bounds, text, (int)strlen(text), &nk_font, background, color);
}

#define TIMELINE_BACKGROUND nk_rgb(30, 32, 36)
#define TIMELINE_LINE nk_rgb(66, 70, 78)
#define TIMELINE_TEXT nk_rgb(170, 174, 182)
#define TIMELINE_CHANGE nk_rgb(64, 104, 150)
#define TIMELINE_KEY nk_rgb(150, 200, 255)
#define TIMELINE_CHOSEN nk_rgb(48, 54, 66)
#define TIMELINE_NOW nk_rgb(255, 102, 0)

static void draw_now(const time_axis_t* axis, sr_fixed_t time, const struct nk_rect* bounds)
{
    fill(time_x(axis, time), (int32_t)bounds->y, 1, (int32_t)bounds->h, TIMELINE_NOW);
}

// Seeks to where the pointer is while a press that began in bounds lasts.
static void scrub(sr_3d_animator_t* animator, const time_axis_t* axis, struct nk_rect bounds)
{
    if (!nk_input_has_mouse_click_down_in_rect(&nk.input, NK_BUTTON_LEFT, bounds, nk_true)) { return; }
    const int32_t x = clamp((int32_t)nk.input.mouse.pos.x - axis->x, 0, axis->width);
    sr_fixed_t time = (sr_fixed_t)((int64_t)x * axis->duration / axis->width);
    // A looping clip's end is its start again, so the furthest is just before it.
    if (time == axis->duration && animator->clips[animator->clip].loops) { --time; }
    sr_3d_animator_seek(animator, time);
}

// The clip's time and length, and the seconds along it, which a press or a drag seeks in.
static void ruler(sr_3d_animator_t* animator, const time_axis_t* axis)
{
    struct nk_rect bounds;
    nk_backbuffer_name_widget(&nk, "Seconds");
    const enum nk_widget_layout_states state = nk_widget(&bounds, &nk);
    if (state == NK_WIDGET_INVALID) { return; }
    if (state == NK_WIDGET_VALID) { scrub(animator, axis, bounds); }
    const int32_t y = (int32_t)bounds.y, h = (int32_t)bounds.h;
    fill((int32_t)bounds.x, y, (int32_t)bounds.w, h, TIMELINE_BACKGROUND);
    const int32_t duration = to_thousandths(axis->duration);
    const int32_t time = to_thousandths(animator->time);
    char text[32];
    snprintf(text, sizeof(text), "%d.%03d/%d.%03d", (int)(time / 1000), (int)(time % 1000), (int)(duration / 1000), (int)(duration % 1000));
    draw_text((int32_t)bounds.x + 2, y + 2, TRACK_NAME_WIDTH - 2, text, TIMELINE_BACKGROUND, nk.style.text.color);

    // A label at each 1, 2 or 5 of a power of ten, the closest that leaves them room.
    const int32_t room = 44;
    int64_t step = 1;
    for (int32_t i = 0; step * axis->width < (int64_t)room * duration; ++i) { step = i % 3 == 1 ? step * 5 / 2 : step * 2; }
    for (int64_t t = 0; t <= duration; t += step)
    {
        const int32_t x = axis->x + (int32_t)(t * axis->width / (duration > 0 ? duration : 1));
        char number[16];
        decimal_text((int32_t)t, number, sizeof(number));
        snprintf(text, sizeof(text), "%ss", number);
        fill(x, y + h - 5, 1, 5, TIMELINE_TEXT);
        draw_text(x + 3, y + 2, axis->x + axis->width - x - 3, text, TIMELINE_BACKGROUND, TIMELINE_TEXT);
    }
    draw_now(axis, animator->time, &bounds);
}

// A track's line: thick between key frames that it blends between and thin between those that are the
// same, with a mark at each key frame, a large one where something changes: at the ends of the thick
// parts, and where what is held, such as whether it is visible, takes another value. A click chooses it.
static void track_line(int32_t index, const sr_3d_animator_t* animator, const time_axis_t* axis)
{
    struct nk_rect bounds;
    const enum nk_widget_layout_states state = nk_widget(&bounds, &nk);
    if (state == NK_WIDGET_INVALID) { return; }
    const track_t* track = &tracks[index];
    if (state == NK_WIDGET_VALID && nk_input_is_mouse_click_in_rect(&nk.input, NK_BUTTON_LEFT, bounds))
    {
        track_chosen = index;
        if (track->animation == NULL && track->node == inspected)
        {
            inspected_bone = track->bone;
            bones_list = NK_MAXIMIZED;
        }
    }
    const struct nk_color background = index == track_chosen ? TIMELINE_CHOSEN : TIMELINE_BACKGROUND;
    const int32_t middle = (int32_t)bounds.y + (int32_t)bounds.h / 2;
    fill((int32_t)bounds.x, (int32_t)bounds.y, (int32_t)bounds.w, (int32_t)bounds.h, background);

    const sr_3d_animation_clip_t* clip = &track->clips[animator->clip];
    const uint32_t count = clip->frames_count;
    bool blends = false;
    bool any = false;
    // Each key frame's mark goes over the line on both sides of it, so it waits for the next one's.
    for (uint32_t i = 0; i < count; ++i)
    {
        const int32_t x = time_x(axis, key_time(clip, i));
        const uint32_t frame = clip->first_frame + i;
        const bool blended = blends;
        const bool goes_on = i + 1 < count || clip->loops;
        blends = goes_on && track_changes(track, ~track->held, frame, i + 1 < count ? frame + 1 : clip->first_frame);
        const bool switches = (i > 0 || clip->loops) && track_changes(track, track->held, frame, i > 0 ? frame - 1 : frame + count - 1);
        if (goes_on)
        {
            const int32_t next = time_x(axis, key_time(clip, i + 1));
            if (blends) { fill(x, middle - 2, next - x, 5, TIMELINE_CHANGE); }
            else { fill(x, middle, next - x, 1, TIMELINE_LINE); }
        }
        if (blended || blends || switches) { fill(x - 1, middle - 4, 2, 9, TIMELINE_KEY); }
        else { fill(x, middle - 2, 1, 5, TIMELINE_TEXT); }
        any = any || blends || switches;
    }
    draw_now(axis, animator->time, &bounds);

    char text[96];
    track_text(track, false, text, sizeof(text));
    draw_text((int32_t)bounds.x + 4, middle - (int32_t)nk_font.height / 2, TRACK_NAME_WIDTH - 8, text, background,
        any ? nk.style.text.color : nk_rgb(120, 124, 132));
}

// A point of the graph: its values, and how high they are in it.
static int32_t graph_y(const struct nk_rect* plot, sr_fixed_t low, sr_fixed_t high, sr_fixed_t value)
{
    return (int32_t)plot->y + (int32_t)plot->h - 1 - (int32_t)(((int64_t)value - low) * ((int32_t)plot->h - 1) / ((int64_t)high - low));
}

// The chosen track's property over the clip, a curve for each of its values, and under it their
// numbers: at the key frame that the pointer is nearest to over the graph, else at the clip's time.
static void graph(const track_t* track, sr_3d_animator_t* animator, const time_axis_t* axis)
{
    static const struct nk_color colors[3] = { { 255, 104, 96, 255 }, { 120, 214, 104, 255 }, { 104, 158, 255, 255 } };
    const sr_3d_animation_clip_t* clip = &track->clips[animator->clip];
    const uint32_t property = (uint32_t)track_property;
    const bool turns = property == SR_3D_NODE_CHANNEL_ROTATION;
    const bool held = (track->held >> property & 1) != 0;

    nk_layout_row_dynamic(&nk, GRAPH_HEIGHT, 1);
    struct nk_rect bounds;
    nk_backbuffer_name_widget(&nk, "Graph");
    const enum nk_widget_layout_states state = nk_widget(&bounds, &nk);
    int32_t pointer = -1;
    if (state == NK_WIDGET_VALID)
    {
        scrub(animator, axis, bounds);
        if (nk_input_is_mouse_hovering_rect(&nk.input, bounds) && !nk_input_is_mouse_down(&nk.input, NK_BUTTON_LEFT)) { pointer = (int32_t)nk.input.mouse.pos.x; }
    }
    const sr_fixed_t time = animator->time;
    const struct nk_rect plot = nk_rect((float)axis->x, bounds.y + 5, (float)axis->width, bounds.h - 10);
    fill((int32_t)bounds.x, (int32_t)bounds.y, (int32_t)bounds.w, (int32_t)bounds.h, TIMELINE_BACKGROUND);

    // Over the curve twice: for how low and high it goes, then to draw it. Between two key frames a
    // rotation's angles bend, so they are worked out every few pixels; the rest go straight.
    const uint32_t count = clip->frames_count;
    const uint32_t spans = clip->loops ? count : count - 1u;
    sr_fixed_t low = SR_FIXED_MAX, high = -SR_FIXED_MAX;
    sr_fixed_t before_now[3] = { 0, 0, 0 };
    sr_fixed_t nearest[3] = { 0, 0, 0 };
    uint32_t nearest_key = 0;
    int32_t nearest_x = -1;
    int32_t values_count = 0;
    for (int32_t pass = 0; pass < 2; ++pass)
    {
        sr_fixed_t values[3], was[3];
        int32_t was_x = 0;
        bool first = true;
        for (uint32_t i = 0; i <= spans; ++i)
        {
            const sr_fixed_t start = key_time(clip, i);
            const sr_fixed_t length = i < spans ? key_time(clip, i + 1) - start : 0;
            const int32_t steps = turns && !held && i < spans ? clamp((time_x(axis, start + length) - time_x(axis, start)) / 4, 1, 64) : 1;
            for (int32_t s = 0; s < steps; ++s)
            {
                const uint32_t key = i % count;
                const uint32_t next = i < spans ? (i + 1) % count : key;
                const sr_3d_pose_t pose = { (uint16_t)(clip->first_frame + key), (uint16_t)(clip->first_frame + next), SR_FIXED_1 * s / steps };
                values_count = track_sample(track, property, &pose, first ? NULL : was, values);
                const sr_fixed_t at = start + (sr_fixed_t)((int64_t)length * s / steps);
                if (pass == 0)
                {
                    for (int32_t k = 0; k < values_count; ++k)
                    {
                        if (values[k] < low) { low = values[k]; }
                        if (values[k] > high) { high = values[k]; }
                    }
                }
                else
                {
                    const int32_t x = time_x(axis, at);
                    for (int32_t k = 0; k < values_count; ++k)
                    {
                        const int32_t y = graph_y(&plot, low, high, values[k]);
                        if (!first)
                        {
                            const int32_t was_y = graph_y(&plot, low, high, was[k]);
                            const int32_t to_y = held ? was_y : y;
                            nk_stroke_line(nk_window_get_canvas(&nk), (float)was_x, (float)was_y, (float)x, (float)to_y, 1, colors[k]);
                            if (to_y != y) { nk_stroke_line(nk_window_get_canvas(&nk), (float)x, (float)to_y, (float)x, (float)y, 1, colors[k]); }
                        }
                        if (s == 0) { fill(x - 1, y - 1, 3, 3, colors[k]); }
                    }
                    if (first || at <= time) { memcpy(before_now, values, sizeof(before_now)); }
                    const int32_t apart = x > pointer ? x - pointer : pointer - x;
                    if (s == 0 && i < count && (nearest_x < 0 || apart < (nearest_x > pointer ? nearest_x - pointer : pointer - nearest_x)))
                    {
                        nearest_x = x;
                        nearest_key = i;
                        memcpy(nearest, values, sizeof(nearest));
                    }
                    was_x = x;
                }
                memcpy(was, values, sizeof(was));
                first = false;
            }
        }
        if (pass == 0)
        {
            char text[24];
            decimal_text(to_thousandths(high), text, sizeof(text));
            const int32_t text_y = low != high ? (int32_t)bounds.y + 2 : (int32_t)(bounds.y + (bounds.h - nk_font.height) / 2);
            draw_text((int32_t)bounds.x + 4, text_y, TRACK_NAME_WIDTH - 8, text, TIMELINE_BACKGROUND, TIMELINE_TEXT);
            if (low != high)
            {
                decimal_text(to_thousandths(low), text, sizeof(text));
                draw_text((int32_t)bounds.x + 4, (int32_t)(bounds.y + bounds.h - nk_font.height) - 2, TRACK_NAME_WIDTH - 8, text, TIMELINE_BACKGROUND, TIMELINE_TEXT);
            }
            else
            {
                // All one value: along the middle.
                low -= SR_FIXED_1;
                high += SR_FIXED_1;
            }
            if (low < 0 && high > 0) { fill(axis->x, graph_y(&plot, low, high, 0), axis->width, 1, TIMELINE_LINE); }
            if (pointer >= 0) { continue; }
            draw_now(axis, time, &bounds);
        }
    }

    // The numbers, those of the curves: an angle can be whole turns from the inspector's.
    sr_fixed_t shown_values[3];
    nk_layout_row_dynamic(&nk, ROW, 1);
    if (pointer >= 0)
    {
        fill(nearest_x, (int32_t)bounds.y, 1, (int32_t)bounds.h, TIMELINE_TEXT);
        memcpy(shown_values, nearest, sizeof(shown_values));
        if (nk_input_has_mouse_click_down_in_rect(&nk.input, NK_BUTTON_RIGHT, bounds, nk_true))
        {
            sr_3d_animator_seek(animator, key_seek_time(clip, nearest_key));
            animator->paused = true;
        }
        char seconds[24];
        decimal_text(to_thousandths(key_time(clip, nearest_key)), seconds, sizeof(seconds));
        nk_labelf(&nk, NK_TEXT_LEFT, "key %u of %u, at %s s", (unsigned)(nearest_key + 1), (unsigned)count, seconds);
    }
    else
    {
        sr_3d_pose_t pose;
        sr_3d_animation_pose(clip, time, &pose);
        pose_at_key(clip, &pose);
        track_sample(track, property, &pose, before_now, shown_values);
        nk_labelf(&nk, NK_TEXT_LEFT, "%s key %u of %u", pose.blend != 0 ? "after" : "at", (unsigned)(pose.frame - clip->first_frame + 1), (unsigned)count);
    }
    nk_layout_row_dynamic(&nk, ROW, 3);
    for (int32_t k = 0; k < values_count; ++k)
    {
        char value[24];
        decimal_text(to_thousandths(shown_values[k]), value, sizeof(value));
        if (values_count == 1) { nk_labelf_colored(&nk, NK_TEXT_LEFT, colors[k], "%s %s", property_names[property], value); }
        else
        {
            const char letter[2] = { property_letters[property][k], 0 }; // Nuklear's formats have no %c.
            nk_labelf_colored(&nk, NK_TEXT_LEFT, colors[k], "%s %s", letter, value);
        }
    }
}

// The key frames of the clip that plays, to look at: a line for each node or bone that it changes,
// and a graph of the chosen one.
static void timeline(sr_3d_world_node_handle_t node, sr_3d_animator_t* animator)
{
    find_tracks(node);
    // A node selected elsewhere chooses its line: if it has many, that of the bone open in the inspector,
    // else the first that moves. To begin with, the first of any that moves is chosen.
    if (track_chosen < 0 || tracks_selected != selected)
    {
        int32_t chosen = -1;
        for (int32_t of_any = 0; of_any < 2 && chosen < 0; ++of_any)
        {
            if (of_any != 0 && track_chosen >= 0) { break; }
            for (int32_t t = 0; t < tracks_count; ++t)
            {
                if (of_any == 0 && tracks[t].node != selected) { continue; }
                if (of_any == 0 && inspected == selected && inspected_bone >= 0 && tracks[t].animation == NULL && tracks[t].bone == inspected_bone)
                {
                    chosen = t;
                    break;
                }
                const bool moves = track_moves(&tracks[t], tracks[t].properties, &tracks[t].clips[animator->clip]);
                if (chosen < 0 || moves) { chosen = t; }
                if (moves) { break; }
            }
        }
        if (chosen >= 0)
        {
            track_chosen = chosen;
            tracks_scroll_y = (nk_uint)(chosen > 1 ? (chosen - 1) * TRACK_HEIGHT : 0);
        }
        tracks_selected = selected;
    }

    // The scrollbar's width is left free on the right, whether there is one or not.
    nk_layout_row_dynamic(&nk, ROW, 1);
    const struct nk_rect across = nk_widget_bounds(&nk);
    const sr_fixed_t duration = clip_duration(&animator->clips[animator->clip]);
    const int32_t width = (int32_t)across.w - TRACK_NAME_WIDTH - (int32_t)nk.style.window.scrollbar_size.x - 4;
    const time_axis_t axis = { (int32_t)across.x + TRACK_NAME_WIDTH, width > 1 ? width : 1, duration > 0 ? duration : 1 };
    ruler(animator, &axis);
    if (tracks_count == 0) { return; }

    const int32_t lines = tracks_count < TRACKS_SHOWN ? tracks_count : TRACKS_SHOWN;
    nk_layout_row_dynamic(&nk, (float)(lines * TRACK_HEIGHT + 4), 1);
    nk_style_push_vec2(&nk, &nk.style.window.group_padding, nk_vec2(0, 0));
    nk_style_push_vec2(&nk, &nk.style.window.spacing, nk_vec2(0, 0));
    if (nk_group_scrolled_offset_begin(&nk, &tracks_scroll_x, &tracks_scroll_y, "tracks", 0))
    {
        nk_layout_row_dynamic(&nk, TRACK_HEIGHT, 1);
        for (int32_t t = 0; t < tracks_count; ++t) { track_line(t, animator, &axis); }
        nk_group_end(&nk);
    }
    nk_style_pop_vec2(&nk);
    nk_style_pop_vec2(&nk);

    const track_t* track = &tracks[track_chosen];
    if (track_property < 0 || (track->properties >> track_property & 1) == 0) { track_property = track_first_property(track, &track->clips[animator->clip]); }
    char text[128];
    track_text(track, true, text, sizeof(text));
    nk_layout_row_dynamic(&nk, ROW, 1);
    nk_label(&nk, text, NK_TEXT_LEFT);
    int32_t properties = 0;
    for (int32_t p = 0; p < PROPERTIES_COUNT; ++p) { properties += track->properties >> p & 1; }
    // A material's have longer names, and take another row past the third.
    nk_layout_row_dynamic(&nk, ROW, (int)(properties > 3 && track->submesh == TRACK_NO_SUBMESH ? properties : 3));
    for (int32_t p = 0; p < PROPERTIES_COUNT; ++p)
    {
        if ((track->properties >> p & 1) == 0) { continue; }
        nk_bool chosen = p == track_property;
        if (nk_selectable_label(&nk, property_names[p], NK_TEXT_CENTERED, &chosen)) { track_property = p; }
    }
    graph(track, animator, &axis);
}

static void animation_window(void)
{
    const bool open = window_begin(WINDOW_ANIMATION);
    if (open)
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
            if (nk_combo_begin_label(&nk, clip, list_size()))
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

            // In tenths, from 4 times as fast backwards to 4 times as fast.
            const int32_t speed_was = (to_thousandths(animator->speed) + 4000 + 50) / 100 - 40;
            nk_layout_row_template_begin(&nk, ROW);
            nk_layout_row_template_push_static(&nk, 40);
            nk_layout_row_template_push_dynamic(&nk);
            nk_layout_row_template_push_static(&nk, 34);
            nk_layout_row_template_end(&nk);
            nk_label(&nk, "Speed", NK_TEXT_LEFT);
            int speed = (int)speed_was;
            nk_slider_int(&nk, -40, &speed, 40, 1);
            if (speed != speed_was) { animator->speed = from_thousandths((int32_t)speed * 100); }
            decimal_text((int32_t)speed * 100, text, sizeof(text));
            nk_labelf(&nk, NK_TEXT_RIGHT, "%sx", text);

            timeline(node, animator);
        }
    }
    window_end(WINDOW_ANIMATION, open);
}

// ---------------------------------------------------------------------------------------------
// Moving the selected node by its handles

// The drag, as it was when it started, in world space: a plane through the node's origin, where the
// pointer met it, and the one or two of the node's axes that it goes along.
static struct
{
    sr_3d_world_node_handle_t node;
    sr_fixed_t origin[3];
    sr_fixed_t normal[3];
    sr_fixed_t from[3];
    int32_t axes_count;
    sr_fixed_t axes[2][3];              // each of length 1
    sr_fixed_t lengths[2];              // what they were made 1 from
    sr_fixed_t local[2][3];             // the same axes in the node's parent's space, their lengths kept
    sr_fixed_t position[3];             // the node's
} move;

// Where the line of sight through a pixel meets the drag's plane. Returns false if it doesn't in front
// of the camera and nearer than the far plane, or meets it too nearly along it.
static bool move_meet(int32_t x, int32_t y, sr_fixed_t point[3])
{
    const sr_3d_camera_t* view = &world->drawn_camera;
    const sr_backbuffer_t* backbuffer = display->backbuffer;
    // The line in view space: from start (a sr_fixed_t), along direction, which has 20 fraction bits
    // for a pixel at a distance to be told from the next.
    const int64_t one = (int64_t)1 << 20;
    const int64_t across = (2 * x - backbuffer->width) * one / backbuffer->width;
    const int64_t up = (backbuffer->height - 2 * y) * one / backbuffer->height;
    int64_t start[3] = { 0, 0, 0 };
    int64_t direction[3] = { 0, 0, -one };
    if (view->projection.type == SR_3D_PROJECTION_PERSPECTIVE)
    {
        direction[0] = across * SR_FIXED_1 / view->projection.x_scale;
        direction[1] = up * SR_FIXED_1 / view->projection.y_scale;
    }
    else
    {
        start[0] = across * view->projection.x_scale / one;
        start[1] = up * view->projection.y_scale / one;
    }
    int64_t world_start[3];
    int64_t world_direction[3];
    int64_t height = 0;                 // the plane's from the start, along its normal
    int64_t slope = 0;                  // the line's against the normal
    for (int32_t k = 0; k < 3; ++k)
    {
        const sr_fixed_t* row = view->transform.m[k];
        world_start[k] = view->transform.t[k] + (row[0] * start[0] + row[1] * start[1] + row[2] * start[2]) / SR_FIXED_1;
        world_direction[k] = (row[0] * direction[0] + row[1] * direction[1] + row[2] * direction[2]) / SR_FIXED_1;
        height += (move.origin[k] - world_start[k]) * move.normal[k] / SR_FIXED_1;
        slope += world_direction[k] * move.normal[k] / SR_FIXED_1;
    }
    if (slope < one / 64 && slope > -one / 64) { return false; }
    const int64_t distance_to = height * one / slope;
    if (distance_to <= 0 || distance_to > view->projection.far) { return false; }
    for (int32_t k = 0; k < 3; ++k) { point[k] = (sr_fixed_t)(world_start[k] + world_direction[k] * distance_to / one); }
    return true;
}

// Starts a drag of the selected node by one of its handles, from a pixel.
static void move_begin(int32_t handle, int32_t x, int32_t y)
{
    const sr_3d_world_node_t* node = sr_3d_world_node(world, selected);
    sr_3d_transform_t transform, local;
    sr_3d_world_node_transform(world, selected, &transform);
    sr_3d_transform_from_placement(&local, &node->placement);
    move_handle = GIZMO_NONE;
    move.node = selected;
    memcpy(move.origin, transform.t, sizeof(move.origin));
    memcpy(move.position, node->placement.position, sizeof(move.position));
    const bool plane = handle >= HANDLE_PLANE;
    move.axes_count = plane ? 2 : 1;
    for (int32_t i = 0; i < move.axes_count; ++i)
    {
        const int32_t axis = plane ? (handle - HANDLE_PLANE + 1 + i) % 3 : handle;
        sr_fixed_t whole[3];
        for (int32_t k = 0; k < 3; ++k)
        {
            whole[k] = transform.m[k][axis];
            move.local[i][k] = local.m[k][axis];
        }
        memcpy(move.axes[i], whole, sizeof(whole));
        if (!normalize(move.axes[i])) { return; }
        move.lengths[i] = dot(whole, move.axes[i]);
        if (move.lengths[i] <= 0) { return; }
    }
    if (plane)
    {
        const sr_fixed_t* a = move.axes[0];
        const sr_fixed_t* b = move.axes[1];
        for (int32_t k = 0; k < 3; ++k)
        {
            move.normal[k] = SR_FIXED_MUL(a[(k + 1) % 3], b[(k + 2) % 3]) - SR_FIXED_MUL(a[(k + 2) % 3], b[(k + 1) % 3]);
        }
    }
    else
    {
        // The plane that holds the axis and faces the viewer most: the line of sight, less what of it
        // goes along the axis.
        const sr_3d_camera_t* view = &world->drawn_camera;
        const bool perspective = view->projection.type == SR_3D_PROJECTION_PERSPECTIVE;
        for (int32_t k = 0; k < 3; ++k) { move.normal[k] = perspective ? move.origin[k] - view->transform.t[k] : view->transform.m[k][2]; }
        if (!normalize(move.normal)) { return; }
        const sr_fixed_t along = dot(move.normal, move.axes[0]);
        for (int32_t k = 0; k < 3; ++k) { move.normal[k] -= SR_FIXED_MUL(along, move.axes[0][k]); }
    }
    if (normalize(move.normal) && move_meet(x, y, move.from)) { move_handle = handle; }
}

// Goes on with the drag of the selected node: moves it from where it was when the drag started by as
// far along the handle's axes as the pointer has gone, an edit as typing its position is.
static void apply_move(void)
{
    if (drag != DRAG_MOVE || move_handle == GIZMO_NONE) { return; }
    sr_3d_world_node_t* node = world != NULL && selected == move.node ? sr_3d_world_node(world, selected) : NULL;
    if (node == NULL)
    {
        move_handle = GIZMO_NONE;
        return;
    }
    sr_fixed_t gone[3];
    if (!move_meet(drag_x, drag_y, gone)) { return; }
    for (int32_t k = 0; k < 3; ++k) { gone[k] -= move.from[k]; }

    int64_t along[2] = { dot(gone, move.axes[0]), 0 };
    if (move.axes_count == 2)
    {
        // The axes needn't be at right angles, under a parent with a scale of its own.
        const int64_t first = along[0];
        const int64_t second = dot(gone, move.axes[1]);
        const int64_t between = dot(move.axes[0], move.axes[1]);
        const int64_t rest = SR_FIXED_1 - between * between / SR_FIXED_1;
        if (rest <= 0) { return; }
        along[0] = (first - second * between / SR_FIXED_1) * SR_FIXED_1 / rest;
        along[1] = (second - first * between / SR_FIXED_1) * SR_FIXED_1 / rest;
    }
    edit_value_t before, after;
    node_value(node, &before);
    for (int32_t k = 0; k < 3; ++k)
    {
        int64_t position = move.position[k];
        for (int32_t i = 0; i < move.axes_count; ++i) { position += along[i] * move.local[i][k] / move.lengths[i]; }
        // Within what its field takes, unless it was already past that.
        int64_t limit = from_thousandths(POSITION_LIMIT);
        const int64_t was = move.position[k] < 0 ? -(int64_t)move.position[k] : move.position[k];
        if (was > limit) { limit = was; }
        node->placement.position[k] = (sr_fixed_t)(position > limit ? limit : position < -limit ? -limit : position);
    }
    node_value(node, &after);
    note_edit(EDIT_NODE, NULL, &before, &after);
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

// Picks what is under a point of the world, before the next frame is drawn.
static void pick(int32_t x, int32_t y, bool double_click)
{
    pick_pending = true;
    pick_double = double_click;
    pick_x = x;
    pick_y = y;
}

// A press that starts a drag, unless it is Nuklear's: over one of its windows.
static void pointer_down(int32_t x, int32_t y, enum nk_buttons button, int32_t kind)
{
    if (nk_window_is_any_hovered(&nk)) { return; }
    drag = kind;
    drag_button = button;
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

// A finger's release: one that hardly moved picks what is under it.
static void touch_up(int32_t x, int32_t y)
{
    if (drag == DRAG_ORBIT && drag_travel <= PICK_TRAVEL_MAX) { pick(x, y, false); }
    drag = DRAG_NONE;
}

static void key(app_key_t key, bool down)
{
    if (down && control_down && key == APP_KEY_Z) { undo_steps += shift_down ? 1 : -1; }
    if (down && control_down && key == (app_key_t)(APP_KEY_A + ('Y' - 'A'))) { ++undo_steps; }
    switch (key)
    {
    case APP_KEY_SHIFT:
        shift_down = down;
        nk_input_key(&nk, NK_KEY_SHIFT, down);
        break;
    case APP_KEY_CONTROL: control_down = down; break;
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

static void free_buffers(void)
{
    sr_3d_z_buffer_destroy(z_buffer);
    sr_3d_z_buffer_destroy(outline_z_buffer);
    sr_3d_z_buffer_destroy(picture_z_buffer);
    if (outline_depths != NULL) { display->allocator.free(display->allocator.data, outline_depths); }
    if (outline != NULL) { display->allocator.free(display->allocator.data, outline); }
    z_buffer = NULL;
    outline_z_buffer = NULL;
    picture_z_buffer = NULL;
    outline_depths = NULL;
    outline = NULL;
}

static void resize(const sr_backbuffer_t* backbuffer)
{
    free_buffers();
    z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, display->allocator);
    outline_z_buffer = sr_3d_z_buffer_create(backbuffer->width, backbuffer->height, display->allocator);
    picture_z_buffer = sr_3d_z_buffer_create(TEXTURE_PICTURE_SIZE, TEXTURE_PICTURE_SIZE, display->allocator);
    outline_depths = (sr_3d_depth_t*)display->allocator.allocate(display->allocator.data,
        sizeof(sr_3d_depth_t) * (size_t)backbuffer->width * (size_t)backbuffer->height);
    const size_t outline_size = sizeof(uint32_t) * (size_t)outline_stride(backbuffer->width) * (size_t)(backbuffer->height + 2 * OUTLINE_WIDTH);
    outline = (uint32_t*)display->allocator.allocate(display->allocator.data, outline_size);
    assert(z_buffer != NULL && outline_z_buffer != NULL && picture_z_buffer != NULL && outline_depths != NULL && outline != NULL);
    memset(outline, 0, outline_size);
}

// A script's targets are Nuklear's widgets, by their names.
static bool find_target(const char* name, const char* window, app_target_t* found)
{
    struct nk_rect bounds;
    if (!nk_backbuffer_find_widget(&nk, name, window, &bounds, found->error, sizeof(found->error))) { return false; }
    found->x = (int32_t)(bounds.x + bounds.w / 2);
    found->y = (int32_t)(bounds.y + bounds.h / 2);
    return true;
}

static uint32_t list_targets(void (*write)(const char* text))
{
    return nk_backbuffer_list_widgets(&nk, write);
}

void app_configure(app_config_t* config)
{
    config->width = 1024;
    config->height = 720;
    config->resize = APP_RESIZE_FOLLOW;
    config->find_target = &find_target;
    config->list_targets = &list_targets;
}

void app_init(sr_display_t* app_display)
{
    display = app_display;
    nk_backbuffer_font(&nk_font, font);
    nk_init_default(&nk, &nk_font);
    nk_backbuffer_widgets_init(&nk);
    resize(display->backbuffer);
    // Two bands for each thread even out the load. An unknown number of threads counts as 2.
    const uint32_t threads = display->run == NULL ? 1 : display->run_threads > 0 ? display->run_threads : 2;
    outline_list = sr_3d_triangle_list_create(display->allocator, (uint16_t)(threads > 1 ? 2 * threads : 1));
    assert(outline_list != NULL);
    init_gizmos();
    for (int32_t i = 0; i < WINDOWS_COUNT; ++i) { window_needs[i] = 200; }     // until they are drawn
    find_packs();
    if (packs_count > 0) { load_pack(0); }
    last_ms = platform_millis();
    input_begin();                          // for the input before the first frame
}

// Whether an animation in the world moves on with time, shown or not, as its timeline does too, or
// particles do.
static bool world_plays(void)
{
    if (world == NULL) { return false; }
    for (sr_3d_world_node_handle_t n = world->root; n != SR_3D_WORLD_NODE_NONE; n = sr_3d_world_node_next(world, world->root, n, false))
    {
        if (sr_3d_world_node(world, n)->kind == SR_3D_NODE_KIND_PARTICLES)
        {
            const sr_3d_particles_t* system = sr_3d_world_node_particles(world, n);
            if (system->count != 0 || system->emitter.rate != 0) { return true; }
        }
        const sr_3d_animator_t* animator = sr_3d_world_node_animator(world, n);
        if (animator == NULL || animator->clips_count == 0 || animator->paused || animator->speed == 0) { continue; }
        if (animator->blend_duration > 0) { return true; }
        // One key frame looks the same at any time.
        if (clip_duration(&animator->clips[animator->clip]) > 0 && !sr_3d_animator_finished(animator)) { return true; }
    }
    return false;
}

void app_frame(void)
{
    // The time since the last frame, at most a tenth of a second (as after the app was hidden).
    const uint32_t now = platform_millis();
    const uint32_t ms = now - last_ms < 100 ? now - last_ms : 100;
    last_ms = now;
    const sr_fixed_t seconds = SR_INT32_TO_FIXED((int32_t)ms) / 1000;

    // The input stays open for the events before the next frame that is drawn.
    if (turn_ms != 0 || world_plays()) { frames_due = SETTLE_FRAMES; }
    if (frames_due == 0) { return; }
    --frames_due;

    nk_input_end(&nk);
    sr_backbuffer_t* backbuffer = display->backbuffer;

    // A click picks from the last frame drawn, which is what was clicked.
    const int32_t gizmo_part = pick_pending ? gizmo_hit(pick_x, pick_y) : GIZMO_NONE;
    const int32_t handle = pick_pending ? origin_hit(pick_x, pick_y) : GIZMO_NONE;
    if (gizmo_part != GIZMO_NONE) { gizmo_click(gizmo_part); }
    else if (handle != GIZMO_NONE)
    {
        // A tap that has already ended moves nothing, but doesn't select what is behind the handle. A
        // double click's first may have selected the node and put its handle there.
        if (pick_double) { frame_selected(); }
        else if (drag == DRAG_MOVE) { move_begin(handle, pick_x, pick_y); }
    }
    else if (pick_pending && world != NULL)
    {
        const sr_3d_world_node_handle_t picked = sr_3d_world_pick(world, SR_3D_NODE_SCOPE_ALL, SR_INT32_TO_FIXED(pick_x), SR_INT32_TO_FIXED(pick_y), NULL);
        if (picked != SR_3D_WORLD_NODE_NONE)
        {
            selected = picked;
            if (pick_double) { frame_selected(); }
        }
    }
    pick_pending = false;
    apply_drag(backbuffer);
    apply_turn((int32_t)ms);
    apply_move();

    // The windows, which may change what is shown, before it is drawn.
    layout_windows(backbuffer->width, backbuffer->height);
    pack_window();
    hierarchy_window();
    inspector_window();
    animation_window();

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
    draw_outline(backbuffer);
    draw_gizmos(backbuffer);
    nk_backbuffer_render(&nk, backbuffer);
    sr_display_present(display);
    input_begin();
}

void app_cleanup(void)
{
    unload_pack();
    nk_backbuffer_widgets_free(&nk);
    nk_free(&nk);
    sr_3d_triangle_list_destroy(outline_list);
    outline_list = NULL;
    free_buffers();
}

// Selects the first node, in the hierarchy's order, that it shows as name: false if there is none.
static bool select_named(const char* name)
{
    if (world == NULL) { return false; }
    for (sr_3d_world_node_handle_t n = world->root; n != SR_3D_WORLD_NODE_NONE; n = sr_3d_world_node_next(world, world->root, n, false))
    {
        char text[96];
        node_text(n, text, sizeof(text));
        if (strcmp(text, name) == 0)
        {
            selected = n;
            return true;
        }
    }
    return false;
}

// Carries out a script's command. A mistake quits, so that the script doesn't go on without it.
static void run_command(const char* text)
{
    static const char select[] = "select ";
    const bool selects = strncmp(text, select, sizeof(select) - 1) == 0;
    if (selects)
    {
        text += sizeof(select) - 1;
        while (*text == ' ') { ++text; }
        if (select_named(text)) { return; }
    }
    char line[160];
    snprintf(line, sizeof(line), selects ? "pack_viewer: no node is called \"%.100s\"\n" : "pack_viewer: no command \"%.100s\": there is select NAME\n", text);
    platform_log(line);
    platform_quit();
}

void app_event(const app_event_t* event)
{
    frames_due = SETTLE_FRAMES;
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
        if (button == NK_BUTTON_LEFT)
        {
            if (down && !nk_window_is_any_hovered(&nk)) { pick(b->x, b->y, b->clicks == 2); }
            // Until the pick finds a handle under it, the drag moves nothing.
            if (down && drag == DRAG_NONE)
            {
                move_handle = GIZMO_NONE;
                pointer_down(b->x, b->y, button, DRAG_MOVE);
            }
            else if (!down && drag == DRAG_MOVE) { drag = DRAG_NONE; }
            break;
        }
        // Shift counts as the button goes down: the drag stays what it was if shift changes.
        if (down) { pointer_down(b->x, b->y, button, button == NK_BUTTON_RIGHT && !shift_down ? DRAG_ORBIT : DRAG_PAN); }
        else if (drag_button == button) { drag = DRAG_NONE; }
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
            pointer_down(event->touch.x, event->touch.y, NK_BUTTON_LEFT, DRAG_ORBIT);
        }
        else if (event->type == APP_EVENT_TOUCH_MOVE) { pointer_move(event->touch.x, event->touch.y); }
        else
        {
            input_button(NK_BUTTON_LEFT, event->touch.x, event->touch.y, false);
            if (event->type == APP_EVENT_TOUCH_UP) { touch_up(event->touch.x, event->touch.y); } else { drag = DRAG_NONE; }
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
    case APP_EVENT_COMMAND:
        run_command(event->command.text);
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
