# Scene graph

The design for issue 327: prefabs of nodes that place meshes, sprites, cameras and lights, with
clips of their transforms; scenes; a world they are instantiated into, which the game changes and
the library draws; and asset packs that hold them. It is shaped by a simplified Unity (GameObject,
Transform, MeshRenderer, Camera, Light, Animator, prefabs), exported from Unity, with M3G a second
importer. An editor is out of scope.

Status: agreed. Decided lists the choices, and Steps the work, in pieces to pick up one at a time.

## How a game uses it

1. The environment is set up in an editor, with placeholder nodes such as spawn points, which the
   game finds as it starts.
2. Game elements are prefabs, instantiated apart from it, as many times as needed, each under a
   node of the environment or of another instance.
3. The game moves nodes, on top of any animation: the player, AI, physics.
4. The library works out what is visible, orders it and draws it: everything but the 2D HUD.

```c
// Once:
const sr_3d_scene_t* level = (const sr_3d_scene_t*)sr_assets_get(pack, SR_ASSETS_TYPE_SCENE, GAME_SCENE_LEVEL);
const sr_3d_prefab_t* goblin_prefab = (const sr_3d_prefab_t*)sr_assets_get(pack, SR_ASSETS_TYPE_PREFAB, GAME_PREFAB_GOBLIN);
const sr_3d_prefab_t* sword_prefab = (const sr_3d_prefab_t*)sr_assets_get(pack, SR_ASSETS_TYPE_PREFAB, GAME_PREFAB_SWORD);
const uint32_t hand_slot = sr_3d_prefab_node_find(goblin_prefab, sr_assets_hash("hand_slot")); // every goblin's
sr_3d_world_t* world = sr_3d_world_create(level, allocator);

// 1. A placeholder, found in the environment.
const sr_3d_world_node_handle_t spawn = sr_3d_world_node_find(world, world->root, sr_assets_hash("spawn_east"));

// 2. A goblin under it, with a sword in its hand: hand_slot is a node of the goblin's prefab that
//    hangs from its hand's bone (see Bones).
const sr_3d_world_node_handle_t goblin = sr_3d_world_instantiate(world, goblin_prefab, spawn);
const sr_3d_world_node_handle_t hand = sr_3d_world_instance_node(world, goblin, hand_slot); // this one's
const sr_3d_world_node_handle_t sword = sr_3d_world_instantiate(world, sword_prefab, hand);
sr_3d_world_node_play(world, goblin, GAME_PREFAB_GOBLIN_CLIP_RUN, 0, SR_3D_PLAY_FROM_START);

// Each frame:
sr_3d_world_advance(world, seconds);                            // clips into the nodes
sr_3d_world_node(world, goblin)->placement.position[0] += step; // 3. then the game
sr_3d_world_draw(world, backbuffer, z_buffer);                  // 4. the sword moves with the hand
sr_display_wait(display);
draw_hud(backbuffer);
sr_display_present(display);

// The goblin drops its sword where it is, then dies: its subtree goes, but not the sword.
sr_3d_world_node_reparent(world, sword, world->root, .in_place = true);
sr_3d_world_node_remove(world, goblin);

// Unloading:
sr_3d_world_destroy(world);
sr_assets_unload(pack);
```

Before, a game held every mesh, transform and animator itself and passed the camera, light and fog
to each `sr_3d_draw_mesh()`, as Ruin Dash does. It still can: nothing in sr_3d's API goes.

## Why

From the M3G corpus (201 files; counts are files unless they say otherwise):

- `m3g_to_header.py` turns a node's animation into a one-bone skin: 2036 of the 2089 animated
  meshes are rigid. A skin's translations are in its positions' steps, so a mesh that travels far
  loses precision (61 files lose 3 bits or more). A node moving a mesh in its own space loses none.
- A node keeps a non-uniform scale, which a skin's uniform one gets wrong (18 files).
- Cameras (192), backgrounds (190, 41 with an image), omni and spot lights (56), fog (14) and
  sprites' places (47 files, 1845 sprites) are dropped.

## Where it lives

A new single header, `lib/sr_3d_scene/sr_3d_scene.h`, which includes `sr_3d.h` alone.
`sr_assets.h` includes it to load prefabs and scenes. `sr_3d.h` stays a renderer of meshes and
sprites, unaware of nodes. `SR_3D_SCENE_IMPLEMENTATION` is defined in one file of `apps/shared/`.

| Type | What it is | Who holds it |
|---|---|---|
| `sr_3d_prefab_t` | nodes and their animations, read-only | a pack, or a header |
| `sr_3d_scene_t` | a prefab, the environment, with the camera, fog and clear | a pack, or a header |
| `sr_3d_world_t` | every instantiated node, as the game changes it | the library |
| `sr_3d_world_node_handle_t` | names a node of a world | the game |

## Prefabs and scenes: what is stored

```c
#define SR_3D_NODE_SCOPE_ALL 0xffffffffu   // Every scope bit: what a stored scope of 0 means.

#define SR_3D_NODE_KIND_GROUP 0            // A node's kind: places its children alone.
#define SR_3D_NODE_KIND_MESH 1             // object: one of the prefab's meshes.
#define SR_3D_NODE_KIND_SPRITE 2           // object: one of the prefab's sprites.
#define SR_3D_NODE_KIND_CAMERA 3           // object: one of the prefab's cameras.
#define SR_3D_NODE_KIND_LIGHT 4            // object: one of the prefab's lights.

#define SR_3D_NODE_HIDDEN 1                // A prefab node's flags: starts hidden.
#define SR_3D_NODE_UNPICKABLE 2            // Neither it nor its subtree is picked.
#define SR_3D_NODE_ON_BONE 4               // Hangs from its parent's skin's bone.
#define SR_3D_NODE_SKIN_POSED_BY_ANIMATION 8 // Its animation poses its skin.

typedef struct
{
    sr_3d_placement_t placement;        // In its parent's space (see Bones for one on a bone). A
                                        // rotation or a scale of all 0 is the identity's.
    uint32_t id;                        // Its name's sr_assets_hash(), or 0 for none.
    uint32_t scope;                     // Which cameras draw it, lights light it and picks reach
                                        // it: those whose scope shares a bit with it. 0 for all.
    uint16_t object;                    // What it holds: an index in the prefab's table for its kind.
    uint16_t parent;                    // A node before it, or 0 for the instance's group.
    uint16_t frame;                     // A sprite's frame of its sheet.
    uint16_t animation;                 // With SR_3D_NODE_SKIN_POSED_BY_ANIMATION, a skinned
                                        // mesh's: the prefab's animation that poses its skin
                                        // (see Animation).
    uint8_t bone;                       // With SR_3D_NODE_ON_BONE: the bone of its parent's skin.
    uint8_t kind;                       // SR_3D_NODE_KIND_*.
    uint8_t flags;                      // SR_3D_NODE_HIDDEN to SR_3D_NODE_SKIN_POSED_BY_ANIMATION.
    uint8_t fade;                       // 0 for opaque, 255 for invisible (see Fades).
    uint32_t reserved;
} sr_3d_node_t;

typedef struct
{
    sr_fixed_t fovy;                    // Perspective: its vertical field of view in degrees.
                                        // Orthographic: the height it sees in world units. The
                                        // aspect is the viewport's, at each draw.
    sr_fixed_t near;
    sr_fixed_t far;
    uint32_t scope;
    uint8_t type;                       // SR_3D_PROJECTION_PERSPECTIVE or _ORTHOGRAPHIC.
    uint8_t reserved[3];
} sr_3d_node_camera_t;

#define SR_3D_NODE_LIGHT_AMBIENT 0
#define SR_3D_NODE_LIGHT_DIRECTIONAL 1
#define SR_3D_NODE_LIGHT_OMNI 2
#define SR_3D_NODE_LIGHT_SPOT 3

typedef struct
{
    sr_3d_color_t color;                // Its intensity multiplied in.
    sr_fixed_t attenuation[3];          // Omni and spot: constant, linear and quadratic (M3G's).
    sr_fixed_t spot_angle;              // Spot: half its cone's angle in degrees.
    sr_fixed_t spot_exponent;           // Spot: how it falls off towards the cone's edge.
    uint32_t scope;
    uint8_t type;                       // SR_3D_NODE_LIGHT_*.
    uint8_t reserved[3];
} sr_3d_node_light_t;

#define SR_3D_NODE_CHANNEL_TRANSLATION 0   // A channel's property: 3 sr_fixed_t.
#define SR_3D_NODE_CHANNEL_ROTATION 1      // 4 values, sr_3d_quaternion_t's 2.30.
#define SR_3D_NODE_CHANNEL_SCALE 2         // 3 sr_fixed_t.
#define SR_3D_NODE_CHANNEL_VISIBLE 3       // 1: 0 hides, held, not blended.
#define SR_3D_NODE_CHANNEL_FADE 4          // 1: 0 to 255, blended.
#define SR_3D_NODE_CHANNEL_FRAME 5         // 1: a sprite's frame, held, not blended.

typedef struct
{
    uint16_t node;                      // A node of the prefab, not 0.
    uint8_t property;                   // SR_3D_NODE_CHANNEL_TRANSLATION to SR_3D_NODE_CHANNEL_FRAME.
    uint8_t reserved;
} sr_3d_node_channel_t;

// Clips of many channels sharing their key frames' times: a key frame holds every channel's
// values one after another, values_count int32_t, as a skin's key frame holds every bone.
typedef struct
{
    const sr_3d_node_channel_t* channels;
    const int32_t* frames;              // frames_count * values_count values.
    const sr_3d_animation_clip_t* clips;// Runs of the frames, as a mesh's clips are of its skin's.
                                        // With none and no channels, its posed skin's mesh's.
    uint16_t channels_count;            // 0 for an animation that only poses skins.
    uint16_t values_count;
    uint16_t frames_count;
    uint16_t clips_count;
    uint16_t node;                      // The node that holds its animator, shared by those on the
                                        // same node; or 0 for the instance's group.
} sr_3d_prefab_animation_t;

typedef struct
{
    const sr_3d_node_t* nodes;          // Parents before their children, after a node 0 left all 0.
    const sr_3d_mesh_t* const* meshes;  // What nodes hold, by their object.
    const sr_3d_sprite_t* const* sprites;
    const sr_3d_node_camera_t* cameras;
    const sr_3d_node_light_t* lights;
    const sr_3d_prefab_animation_t* animations;
    uint16_t nodes_count;
    uint16_t meshes_count;
    uint16_t sprites_count;
    uint16_t cameras_count;
    uint16_t lights_count;
    uint16_t animations_count;
} sr_3d_prefab_t;

#define SR_3D_SCENE_CLEAR_NONE 0           // Neither: the caller clears.
#define SR_3D_SCENE_CLEAR_Z_BUFFER 1       // The z-buffer alone, to draw over what is drawn.
#define SR_3D_SCENE_CLEAR_COLOR 2          // The z-buffer and background_color, with
                                           // background_image scaled over it if there is one.

typedef struct
{
    const sr_3d_prefab_t* environment;
    const sr_backbuffer_t* background_image;
    const sr_3d_fog_t* fog;             // Every mesh's and sprite's, or NULL for none.
    uint16_t camera;                    // The environment's camera node, or 0 for none.
    uint8_t clear;                      // SR_3D_SCENE_CLEAR_*.
    uint8_t background_color[3];
} sr_3d_scene_t;
```

- **A field left 0 is its default**, in what is stored: a node of a kind and an object is drawn
  whole where its instance is. So a prefab's node 0 stands for its instance's group, left all 0 as
  the group is the game's to place, and an index of 0 names no other node. A bone or an animation
  of 0 is a real one, so a flag says whether the node has one. Live nodes hold what those resolve
  to, and a live scope of 0 is none.
- **One object a node.** A Unity GameObject with a MeshRenderer and a Light becomes two nodes, the
  light a child at the identity. M3G's Mesh, Sprite3D, Camera, Light and Group are one each.
- **The background and fog are the scene's**, as M3G's World holds one Background and Unity's
  RenderSettings one fog. M3G's fog is per appearance: the importer takes the one most meshes use
  and warns about the rest.
- **Ids are a prefab's own**, so every goblin has its `hand_slot`. Names needn't be unique: a find
  gives the first, and a walk finds them all.
- **Prefabs within prefabs** are flattened by the exporter. Their meshes are still shared.
- Either can be a `const` struct in a header, with no pack.
- **Nodes, cameras and lights have no pointers**, so a pack's are read in place. Instantiating copies
  the nodes into the world, which is the only copy made of them.

## The world: what changes

```c
typedef uint32_t sr_3d_world_node_handle_t; // A node of a world.
#define SR_3D_WORLD_NODE_NONE 0         // No node, so a zeroed handle is none.
#define SR_3D_WORLD_NODE_NO_BONE 0xff   // Hangs from its parent, not from a bone.

typedef struct
{
    // The caller's to change. Advance writes what clips animate.
    sr_3d_placement_t placement;
    sr_3d_pose_t pose;                  // A skinned mesh's, unless an animation poses its skin.
    uint32_t id;
    uint32_t scope;
    uint16_t frame;                     // A sprite's.
    uint8_t fade;
    bool visible;                       // False hides it and its subtree, which can still be picked.
    bool pickable;                      // False leaves it and its subtree out of picks.
    // To read.
    uint8_t kind;
    uint8_t bone;
    const void* object;
    sr_3d_world_node_handle_t parent;   // SR_3D_WORLD_NODE_NONE for the world's root alone.
    sr_3d_world_node_handle_t first_child;
    sr_3d_world_node_handle_t next_sibling;
    sr_3d_transform_t world;            // Its world transform, as the last draw made it.
    // The library's: its generation, its instance's first index, its animators, a held frame.
} sr_3d_world_node_t;

typedef struct
{
    // The caller's to change, set from the scene.
    sr_3d_world_node_handle_t camera;   // The camera node drawn through.
    const sr_3d_fog_t* fog;
    const sr_backbuffer_t* background_image;
    uint8_t background_color[3];
    uint8_t clear;                      // SR_3D_SCENE_CLEAR_*.
    // To read.
    sr_3d_world_node_handle_t root;     // The environment's instance: every node is under it.
    sr_3d_camera_t drawn_camera;        // What the last draw drew through and lit with.
    sr_3d_light_t drawn_light;
    // The library's: the chunks of nodes and animators.
} sr_3d_world_t;

sr_3d_world_t* sr_3d_world_create(const sr_3d_scene_t* scene, sr_allocator_t allocator);
void sr_3d_world_destroy(sr_3d_world_t* world);

// The tree.
sr_3d_world_node_handle_t sr_3d_world_instantiate(sr_3d_world_t* world, const sr_3d_prefab_t* prefab, sr_3d_world_node_handle_t parent);
sr_3d_world_node_handle_t sr_3d_world_node_add(sr_3d_world_t* world, uint32_t kind, const void* object, sr_3d_world_node_handle_t parent);
void sr_3d_world_node_remove(sr_3d_world_t* world, sr_3d_world_node_handle_t node);
#define sr_3d_world_node_reparent(world, node, ...) ...                 // the parent, then .in_place by name
#define sr_3d_world_node_reparent_to_bone(world, node, parent, ...) ... // the bone, then .in_place by name
sr_3d_world_node_t* sr_3d_world_node(const sr_3d_world_t* world, sr_3d_world_node_handle_t node);
uint32_t sr_3d_prefab_node_find(const sr_3d_prefab_t* prefab, uint32_t id);
sr_3d_world_node_handle_t sr_3d_world_instance_node(const sr_3d_world_t* world, sr_3d_world_node_handle_t instance, uint32_t index);
sr_3d_world_node_handle_t sr_3d_world_node_find(const sr_3d_world_t* world, sr_3d_world_node_handle_t instance, uint32_t id);
sr_3d_world_node_handle_t sr_3d_world_node_next(const sr_3d_world_t* world, sr_3d_world_node_handle_t within, sr_3d_world_node_handle_t node, bool skip_children);
void sr_3d_world_node_transform(const sr_3d_world_t* world, sr_3d_world_node_handle_t node, sr_3d_transform_t* transform);

// Animation.
void sr_3d_world_node_play(sr_3d_world_t* world, sr_3d_world_node_handle_t node, uint32_t clip, sr_fixed_t blend_seconds, uint32_t flags);
sr_3d_animator_t* sr_3d_world_node_animator(const sr_3d_world_t* world, sr_3d_world_node_handle_t node);
void sr_3d_world_advance(sr_3d_world_t* world, sr_fixed_t seconds);

// Drawing and picking.
#define sr_3d_world_draw(world, backbuffer, ...) ...    // .z_buffer, then .camera and .run by name
sr_3d_world_node_handle_t sr_3d_world_pick(const sr_3d_world_t* world, uint32_t scope, sr_fixed_t x, sr_fixed_t y, sr_3d_hit_t* hit);
```

- **An instance** is a group node, its prefab's node 0, holding its prefab's roots, and its handle is that group's. So
  one handle places, moves, hides, fades or removes the whole of it. The world's root is the
  environment's instance; a NULL scene gives a bare group.
- **Instantiate and add** link the new node first among its parent's children, at the identity.
  They return `SR_3D_WORLD_NODE_NONE`, with the world as it was, if memory runs out.
- **Reparent** takes the node's subtree with it and keeps its placement, as M3G's `addChild()` and
  Unity's `SetParent(p, false)` do, so it moves in the world. Keeping its place would mean
  splitting a transform back into a placement, which a non-uniform scale under a rotation can't
  always be. The new parent can't be in the node's subtree (asserted).
- **Remove** takes the node's subtree with it, other instances in it included, and never the
  world's root (asserted). What should outlive it is reparented first.
- **`sr_3d_world_node()`** returns NULL for a removed node, which is how a game asks whether a
  goblin is still there. Every other function asserts that its handles are live.
- **Finding.** A handle is a world's, so a prefab can't give one: `sr_3d_prefab_node_find()` gives a
  node's index in the prefab, the same for every instance, or 0 for none.
  `sr_3d_world_instance_node()` turns it into one instance's handle with no search, or
  `SR_3D_WORLD_NODE_NONE` if that node was removed or the index is 0: were that the group, removing
  a node not found would remove the instance. Find once a prefab, then take the node at each
  spawn. `sr_3d_world_node_find()` does both, searching at each call, for what is found once, such
  as the environment's placeholders. An index passed as a handle is caught: its generation is 0.
- **`sr_3d_world_node_transform()`** walks a node's parents from their current placements and
  poses, for a node wanted before the draw, such as one a camera follows.
- **`sr_3d_world_pick()`** meets the ray through a point of the last draw's viewport with every
  pickable mesh and sprite node whose scope shares a bit with the one given, and returns the
  nearest. Hidden ones too: a hidden quad or simple mesh can be what picks a detailed one. The scope says what this pick looks for, as M3G's `pick()` and Unity's layer mask
  do; a node's `pickable` whether it can be picked at all.

### Walking the tree

```c
// Every node, depth first, a hidden subtree skipped whole. No stack: next goes to the first
// child, else the next sibling, else back up through the parents, and stops at within.
for (sr_3d_world_node_handle_t n = world->root; n != SR_3D_WORLD_NODE_NONE; )
{
    const sr_3d_world_node_t* node = sr_3d_world_node(world, n);
    if (node->visible) { visit(node); }
    n = sr_3d_world_node_next(world, world->root, n, !node->visible);
}

// A node's children. An instance's are its prefab's roots, so the world root's are the
// environment's roots and whatever was put beside them.
for (sr_3d_world_node_handle_t c = sr_3d_world_node(world, n)->first_child; c != SR_3D_WORLD_NODE_NONE;
    c = sr_3d_world_node(world, c)->next_sibling) { ... }

// Up to the world's root.
for (sr_3d_world_node_handle_t p = sr_3d_world_node(world, n)->parent; p != SR_3D_WORLD_NODE_NONE;
    p = sr_3d_world_node(world, p)->parent) { ... }

// Every spawn point: the nodes of one name.
for (sr_3d_world_node_handle_t n = world->root; n != SR_3D_WORLD_NODE_NONE; n = sr_3d_world_node_next(world, world->root, n, false))
{
    if (sr_3d_world_node(world, n)->id == spawn_id) { spawns[spawns_count++] = n; }
}
```

A walk that removes nodes takes the next one, children skipped, before it removes.

### Storage

Nodes and animators are each a pool of fixed-size chunks, with a table of pointers to them:

```
table:   | chunk 0 | chunk 1 | chunk 2 |        node i = table[i >> 5][i & 31]
              |         |         |
              v         v         v
         | 0..31 | | 32..63 | | 64..95 |        each chunk its own allocation, never moved
```

- **Nothing moves.** A pointer from `sr_3d_world_node()` or `sr_3d_world_node_animator()` holds
  until its node is removed, however the world grows. Nothing is copied to grow but the table, which
  doubles: 4 bytes for every 32 nodes. A table rather than a chain of chunks: a chain is walked for
  every access by index.
- **No large block is needed**, and a pool's chunks are all one size, which suits the ESP32's heap.
  A node is about 190 bytes there, a chunk of 32 about 6 KB (`SR_3D_WORLD_CHUNK_NODES`, a power
  of two).
- **When it allocates:** at create, instantiate and add, when a pool is full, and never at advance
  or draw. Chunks are kept for reuse until the world is destroyed.
- **Handles** are a 16-bit index and a 16-bit generation, from 1, which goes up as the node is
  removed, so a handle kept too long is caught rather than naming the next node there.
- **An instance's nodes are a run of consecutive indices**, its prefab's nodes in order with its
  group as node 0, so a clip's channel or `sr_3d_world_instance_node()` reaches a node by adding its index in
  the prefab to the run's first, with no table an instance. A run can cross chunks. It is freed once
  every node in it is removed, one reparented elsewhere included. Free runs are reused first fit and
  merged with their neighbours, so spawning and removing one prefab fits its own holes.
- **What a prefab holds isn't copied**: meshes, sprites, key frames and clips are read where they
  are. A node copies only what it can change.

## Animation

- **An animation is on a node**, as Unity's Animator is on a GameObject, and instantiating gives
  that node an `sr_3d_animator_t`, unchanged, playing its first clip: a door and a fan play apart,
  and so do two goblins. M3G's clip is an AnimationController: a character's actions are
  controllers over the same nodes, which the game picks between by weight. Those are the clips of
  animations on the nodes' common ancestor, which share its animator, so that one play switches
  them all. A controller that shares no node with another plays from instantiating as an
  animation's only clip. One animation for a whole file would store every node's values at every
  key frame any node needs: 17 MB for the corpus against 3.3 MB apart. So each node keeps its own
  key frames, and nodes are merged while that costs at most a quarter more, as each animation
  costs time every frame: in the files with most, that halves them.
- **An animation's first clip is its resting one**, as it plays from the moment of instantiating: a
  door's is shut, not opening. Importers write Unity's default state first.
- **`sr_3d_world_advance()`** advances every animator, then writes its channels into the nodes. A
  channel no clip animates is the caller's alone. The caller writes after advancing and playing,
  and before drawing.
- **`sr_3d_world_node_play()`** plays a clip on a node's animator and writes its channels at once,
  so a clip played on an event shows this frame; without that, a cut would show a frame late.
- **Events** are each animator's own:
  ```c
  sr_3d_world_advance(world, seconds);
  const sr_3d_animator_t* animator = sr_3d_world_node_animator(world, door);
  if (animator->events & SR_3D_ANIMATOR_FINISHED) { sr_3d_world_node_play(world, door, GAME_PREFAB_DOOR_CLIP_CLOSED, 0, SR_3D_PLAY_FROM_START); }
  ```
- **Values** are `sr_fixed_t`, rotations 2.30, blended by `sr_3d_linear_interpolate()` and
  `sr_3d_quaternion_interpolate()`; visibility and frames step. A node only turning stores 4 values
  a key frame. 16-bit values, as skins have, would halve it at a loss of range: not until content
  needs it.
- **An animation poses a skin** (`SR_3D_NODE_SKIN_POSED_BY_ANIMATION`): the skin plays its mesh's
  clip of the same index, at the animator's time. Its key frames are its own, so as a blend starts
  it holds the one it was nearest, as the animator does. Without the flag the caller sets the node's
  `pose`.
- **An animation with no channels and no clips plays its mesh's**: those of the first skin that
  it poses, in the prefab's order. So a character's clips are stated once, in its mesh, and
  importers and `make_pack.py` write none for it.
- A removed or reparented node's channels: none are written for a removed one; a reparented one's
  go on, in its new parent's space.

### Writes that change nothing

Advance writes every channel at every call, even of an animator that is paused or finished. Unity's
Mecanim does the same, and it is a known cost there, more for what it invalidates than for the
writes: a value written again unchanged still marks its transform or canvas dirty, so nothing
downstream can be kept. Here a draw keeps the transforms of nodes that haven't moved, and group
bounds may follow:

- **Compare values, don't mark writes.** A node is dirty if its placement differs from the one its
  kept transform was made of (`placed_from`) or its parent's transform was made anew, not because
  something wrote to it. The game writes straight into nodes, so a flag would miss its changes
  anyway. An unchanged pose gives exactly the same values again, so comparing is enough. A node on
  a bone is always placed. A banded display's records compare already.
- **The writes stay.** Skipping them changes what callers see: a game that adds to an animated
  position each frame relies on advance to set it first, and would drift. A seek, speed or clip
  changed while paused must still show. On the ESP32 they cost about 4.5 us an animator, under 1% of
  a frame for 112 of them.

### Bones

A skin's bones aren't nodes: a key frame holds each bone's transform from the mesh at rest, so
there is no skeleton to walk (`sr_3d_skin_t`). A node can still hang from one, its parent the
skinned mesh's node and `bone` the bone. Between the two goes `sr_3d_skin_bone_transform()` in the
mesh's pose, so the node's placement is in the mesh's space, against the mesh at rest, and not from
the bone. Put a group there, a slot such as `hand_slot`, and anything instantiated under it is
placed from the hand.

- **Unity**: a GameObject under a bone's Transform becomes a child of the SkinnedMeshRenderer's
  node on that bone, its placement taken in the bind pose. The bones' own GameObjects aren't nodes:
  their animation is the skin's.
- **M3G**: a node under a bone's node, in a SkinnedMesh's skeleton, alike.

## Drawing

`sr_3d_world_draw()` is a run of the calls a caller makes now, so deferral, banding, threads and
recording are unchanged:

1. **World transforms**, depth first: `parent's world * placement`, or for a node on a bone
   `parent's world * bone * placement`. A subtree neither visible nor pickable is skipped. One that
   is hidden alone is placed, for picks. A node is drawn when it is visible, its scope meets the
   camera's and neither it nor what is above it is faded out. sr_3d culls each mesh by its
   bounding box.
2. **The camera**: `.camera`, the game's own, or the world's camera node, its transform less its
   scale and its projection at the viewport's aspect. One or the other (asserted).
3. **The light**: the first directional light whose scope meets the camera's, or black, which
   leaves the materials' ambient (see Lights).
4. **The clear**, as the world's `clear` says.
5. **The parts in order** (below): `sr_3d_draw_mesh()` for each part of a mesh, and
   `sr_3d_draw_sprites()` for each run of sprites, staged a few at a time, as sr_3d copies them.

sr_3d copies each draw's camera, light, model, pose and sprites as it defers them. The meshes,
materials, textures, fog and background image must stay until the frame is presented, as they do in
a pack, so nodes can be changed and removed as soon as the draw returns.

What the world doesn't hold can be drawn after it, with `world->drawn_camera`,
`world->drawn_light` and `world->fog`.

### Order

M3G 2.0's. Ordering is the renderer's: nodes are laid out as the game sees them, one a GameObject,
and no mesh is split to suit it. What is ordered is parts: a part is a mesh node's submeshes of
one layer and one kind, opaque or blended, found from their materials at each draw. Most
meshes are one part. A car body with glass windows is one node and two parts, so that a tree behind
the car is drawn before the glass and seen through it.

1. By layer, lowest first: the material's or the sprite's (`sr_3d_material_t::layer`).
2. Opaque before blended. A part is blended when its materials blend (`transparency`,
   `SR_3D_BLEND_ADD`, an alpha pixmap), and every part of a node that fades. A keyed sprite is
   opaque, an alpha or additive one blended.
3. Blended parts back to front, by the view-space z of their node's origin: one key a node.
4. Then by the node's index and the part's, so no two parts are equal and one order is right.

**Sorting links in the nodes.** Each draw links the nodes it draws, by index, and merge sorts the
links, so it allocates nothing and keeps nothing between frames: about 8 bytes a node. Opaque nodes
start in order and are only walked. A node's parts are drawn in ascending order, so it is in the list
once, at its next part: those with more wait until the rank they were drawn at is done, then are
sorted and merged back in. As the order is total, the result is the same whatever order the list
started in, and so are the regression hashes. With 112 blended parts in random order it costs at
most 0.6% of a frame on the ESP32, a cut or not.

A part is drawn by `sr_3d_draw_mesh()` with a new `.submeshes`, a mask of the submeshes to draw,
0 for all: a mesh has at most 32. A mesh of two parts transforms its vertices twice (issue 366).
Opaque parts keep index order (issue 365 for front to back).

### Layers

An `int8_t layer`, -63 to 63 and 0 by default, on `sr_3d_material_t` and `sr_3d_sprite_t`, where
M3G (the Appearance) and Unity (a material's render queue) have it. sr_3d's own draw calls don't
read it. The pack's material record takes it in a reserved byte, which older packs hold as 0; the
sprite record grows by 4 bytes at its end.

### Fades

A node's `fade` and its ancestors', what each leaves multiplied, are its draw's:
`sr_3d_draw_mesh_args_t::fade` and `sr_3d_sprite_instance_t::fade`. It is a fade as theirs is, 0 for
opaque, rather than an alpha, so that a node left to its defaults shows. `m3g_to_header.py` then stops baking constant alpha factors into
materials and sprites' images, and keeps animated ones.

### Lights

sr_3d has one directional light, and a material's ambient colour stands for ambient light, which the
importers bake in. Prefabs hold every M3G and Unity light, so that packs needn't change when sr_3d
lights more (issue 360), but only the one above is drawn with.

### The background image

`sr_3d_clear()`'s image must be the backbuffer's size, which a pack's isn't, and staging one takes
434 KB at 466x466. Drawing it with `sr_draw_image()` after the clear would draw the deferred clear
at once, before `sr_display_wait()`, and lose preparing while the last frame is sent. So
`sr_3d_clear_args_t::image` takes any size, stretched to the viewport as `sr_draw_image()` scales,
still deferred. The pixels are the same for today's callers. M3G's crop and repeat become an image
of the crop.

### Clearing the z-buffer alone

`SR_3D_SCENE_CLEAR_Z_BUFFER` draws a world over what is drawn: a first-person weapon or a 3D HUD
over the world, or a world over a 2D background. It is Unity's Depth only clear, and M3G's
Background with its colour clear off.

```c
sr_3d_world_draw(world, backbuffer, z_buffer);      // SR_3D_SCENE_CLEAR_COLOR
sr_3d_world_draw(hud, backbuffer, z_buffer);        // SR_3D_SCENE_CLEAR_Z_BUFFER, over it
sr_display_wait(display);                           // prepares both while the last frame is sent
```

Today the second would draw the first at once: `sr_3d_clear()`, `sr_3d_z_buffer_clear()` and a draw
with another camera or light all draw what is queued. So in sr_3d:

- The queue's groups each hold their camera and light.
- A group can start with a deferred clear of the z-buffer alone,
  `sr_3d_clear(backbuffer, z_buffer, 0, .z_buffer_only = true)`, its colour ignored. Preparing
  doesn't read the z-buffer, so every group still prepares at `sr_display_wait()`, and drawing
  clears each band's rows between them.

## Pack records

Two new types, `SR_ASSETS_TYPE_PREFAB = 7` and `SR_ASSETS_TYPE_SCENE = 8`, so the format's version
stays: today's packs load, and older builds skip them.

```c
typedef struct
{
    uint32_t nodes_offset;          // nodes_count sr_3d_node_t.
    uint32_t meshes_offset;         // meshes_count uint32_t, each a mesh's index.
    uint32_t sprites_offset;        // sprites_count uint32_t, each a sprite's index.
    uint32_t cameras_offset;        // cameras_count sr_3d_node_camera_t.
    uint32_t lights_offset;         // lights_count sr_3d_node_light_t.
    uint32_t animations_offset;     // animations_count sr_assets_file_animation_t.
    uint16_t nodes_count;
    uint16_t meshes_count;
    uint16_t sprites_count;
    uint16_t cameras_count;
    uint16_t lights_count;
    uint16_t animations_count;
} sr_assets_file_prefab_t;          // 36 bytes

typedef struct
{
    uint32_t channels_offset;       // channels_count sr_3d_node_channel_t.
    uint32_t frames_offset;         // frames_count * values_count int32_t.
    uint32_t first_clip;            // Its clips, a run of the clips' section.
    uint16_t channels_count;
    uint16_t values_count;
    uint16_t frames_count;
    uint16_t clips_count;
    uint16_t node;                  // Or 0xffff.
    uint16_t reserved;
} sr_assets_file_animation_t;       // 24 bytes

typedef struct
{
    uint32_t environment;           // A prefab's index, or SR_ASSETS_NONE for an empty one.
    uint32_t background_texture;    // A texture's index, or SR_ASSETS_NONE.
    sr_3d_fog_t fog;                // Its far_distance is 0 for no fog.
    uint16_t camera;                // A node's index, or 0.
    uint8_t clear;
    uint8_t background_color[3];
    uint8_t reserved[2];
} sr_assets_file_scene_t;           // 28 bytes
```

- **A prefab's clips have no names in the pack**: "<mesh>/<clip>" is a mesh's, and a prefab often
  shares its mesh's name. The ids header gives their indices (`GAME_PREFAB_GOBLIN_CLIP_RUN`).
- **Load checks**, as a pack is untrusted: a parent before its child; an object in its section and
  of its kind; a bone's parent a skinned mesh with that bone; a frame in its sheet; no scale of 0,
  but for all three; a node 0 all 0; no bone or animation without its flag;
  a channel's node and property, and their values summing to `values_count`; clips within the
  frames, key frames within the pack; one animation a node at most; a posed skin's mesh with as
  many clips as its animation plays, or more; a scene's camera a camera node; a camera's angle and planes;
  rotations of length 1; key frames' values as their nodes' fields.
- **The writer** takes `sr_3d_prefab_t` and `sr_3d_scene_t` entries, and writes what they point to
  once, as for meshes, with nodes, cameras, lights and fog as they are in memory.

## Importers

**`m3g_to_header.py`** writes a prefab a file, and a scene too when it holds a World:

- A Mesh in its node's space, not flattened: one that several nodes use is written once. A rigid
  mesh's node animation becomes channels, not a one-bone skin, and a sprite's node's alike. A
  SkinnedMesh's skin has its group's clips and is posed by its animation. Clips are named after
  their controllers' userIDs.
- Sprites placed by their nodes. Crop animation is dropped: the corpus's slides the crop by
  fractions of a texel, which no sheet's frames hold, and none steps on a grid.
- Cameras, the active one the scene's; the background; fog; every light.
- Layers on materials and sprites, alpha factors on nodes. A mesh is never split.
- `--flatten` keeps today's output, for a caller without scenes.

**`MeshExporter.cs`** writes a Unity prefab as a prefab and a Unity scene as a scene, into the pack
with every mesh, sprite and material they use:

- Transforms mirrored to right-handed as meshes are (`ToRightHanded`), a camera's and a light's
  forward becoming -z.
- A camera's field of view or orthographic size, planes, background colour and culling mask; lights
  (point as omni, area dropped with a warning); RenderSettings' linear fog.
- An Animator's clips sampled on its Transforms, as skins' are. Bones as above.
- A GameObject's layer as its scope bit (`1 << layer`), and culling masks as scopes. A material's
  render queue, less its queue's base (Geometry+1 is 1), as its layer.
- A GameObject with none of these is a group: that is what a spawn point is.
- A tagged GameObject's id is its name's hash, and others have none. An untagged, active group is
  folded into its children unless it scales unevenly above one that turns. Built (step 20).
- Export Asset Pack (Flattened)... keeps the export of a prefab as one mesh, as `--flatten` does.
- An Animator's clips are one animation on its node, every node under it down to the next
  Animator sampled together, as a skin's bones are, posing its skins. Built (step 21).

**`make_pack.py`** packs prefab and scene headers, and `--view` draws a pack's scene.

## Steps

Each is one branch, landed on its own with its tests, `CHANGELOG.md` line and Doxygen, and leaves
master working. Take one whose needs have landed. S is a field or a function and its test, M a
part of a file, L the most one branch should hold: split it if it grows.

| # | Step | Size | Needs |
|---|---|---|---|
| 1 | Layers on materials and sprites, and in packs | S | |
| 2 | `.submeshes`, and whether a material blends | M | |
| 3 | `sr_3d_clear()` takes an image of any size | M | |
| 4 | The queue's groups hold their camera and light | M | |
| 5 | The deferred clear of the z-buffer alone | M | 4 |
| 6 | The header, its types, pools and handles | M | |
| 7 | The tree: instantiate, add, remove, reparent, walk, find | M | 6 |
| 8 | World transforms and bones | S | 7 |
| 9 | Drawing, in index order | M | 8 |
| 10 | Order: parts, sorted by links in the nodes | M | 1, 2, 9 |
| 11 | Animation | L | 9 |
| 12 | Picking; the background image and clear modes | S | 3, 5, 9 |
| 13 | Cost on the ESP32 | M | 10, 11 |
| 14 | An example game loop, as an app | M | 10, 11 |
| 15 | Pack records: load, check, write | L | 1, 9 |
| 16 | `make_pack.py`: prefabs, scenes, `--view` | M | 12, 14, 15 |
| 17 | M3G: the still scene | L | 16 |
| 18 | M3G: node animation as channels | M | 11, 17 |
| 19 | M3G: sprites placed (issue 328) | M | 17 |
| 20 | Unity: still prefabs and scenes | L | 16 |
| 21 | Unity: animation and bones | M | 11, 20 |

Steps 1, 2, 3, 4 and 6 can start now, in any order and at the same time. All but 6 are in `sr_3d.h`,
so whoever lands second brings master in. 6 to 11 are the shortest way to a game using it.

**sr_3d.** Read `lib/sr_3d/AGENTS.md` first. Every golden hash stays as it is.

1. **Layers.** The field on both structs, the pack's records, the writer, `make_pack.py`'s and
   `MeshExporter.cs`'s copies of them. *Done when* a layer survives a pack, and a pack from before
   loads with 0.
2. **`.submeshes`** in the draw arguments and `sr_3d_mesh_instance_t`, and a public
   function saying whether a material blends, which the order needs and sr_3d keeps to itself
   today. A banded display's record must see the mask. *Done when* an opaque mesh drawn in
   two masks gives the pixels of one draw, at 1, 3 and 8 bands, and `/perf` shows whole meshes cost
   what they did.
3. **The clear's image** stretched to the viewport, with a keyed one's key left. *Done when* an
   image of another size gives the pixels of `sr_draw_image()`, banded and whole.
4. **Groups.** Camera and light move from the queue into its groups, and a draw with another one no
   longer draws what is queued. *Done when* two cameras in one frame give today's pixels, prepared
   at one `sr_display_wait()`.
5. **`.z_buffer_only`**, ahead of any group, its rows cleared in each band as it is drawn. The
   trap: `sr_3d_z_buffer_clear()` resets the whole buffer's masks, and bands draw on two threads.
   *Done when* two passes with a clear between them match the same passes into a pixmap.

**The scene library.** New files only, so it conflicts with nothing.

6. **Storage.** The folder (the three build lists, `AGENTS.md`, `CLAUDE.md`, Layout,
   `apps/shared/`, `backbuffer.dox`), every type above, the pool, handles and index runs, and
   create and destroy. *Done when* `check.c` takes and frees runs in a random order, against a
   plain model: handles go stale, neighbours merge, pointers hold, and a failing allocator leaves
   the pool as it was.
7. **The tree.** *Done when* `check.c` covers each walk above, an instance inside another, one
   prefab index giving each of two instances its own node, a node that outlives its instance,
   removing while walking, and a failed instantiate.
8. **Transforms.** The depth-first pass, `sr_3d_world_node_transform()` and nodes on bones. *Done
   when* both agree with transforms multiplied by hand, non-uniform scale under rotation included.
9. **Drawing** by index: camera, light, colour clear, fog, visibility, scopes and fades. Adds
   `apps/demo/tests_scene_graph.c`, the first pixels. *Done when* it matches the same draws made by
   hand, at 1, 3 and 8 bands.
10. **Order.** *Done when* a tree shows through a car's window from both sides, two layers and a
    fading node come out right, and shuffling the list first changes no pixel.
11. **Animation.** The animators' pool, play, advance, channels, posed skins. If it grows,
    skins are a step of their own. *Done when* a door, two goblins at different times, a blend and
    a clip played on an event are right, and a posed skin matches the mesh's own animator.
12. **Picking, and clears.** *Done when* picks by scope hit what is drawn at that pixel, and a world
    over another matches its golden.
13. **Cost.** A perf suite entry: a world of the corpus's size against the same draws by hand, and
    a camera cut with many blended parts. Also many finished and paused animators, advance apart from
    the draw (Writes that change nothing). Needs the boards. *Done when* the numbers are in the
    issue, with one for anything over 2% of the frame.
14. **An example**, `apps/` and one file: the four points of How a game uses it, its prefabs `const`
    structs, so it needs no pack. *Done when* it reads well. What doesn't is a change to this
    design: settle that before 17 and 20.

**Packs and importers.**

15. **Packs.** Both types, every check above, the writer. Read `lib/sr_assets/AGENTS.md`. *Done
    when* step 9's scene written and loaded draws the same pixels, in `pixel888` too, and a pack
    with each check's field damaged returns NULL.
16. **`make_pack.py`** takes the two from headers, writes the ids header's names and clip indices,
    and `--view` draws a scene. *Done when* step 14's example runs from a pack.
17. **M3G, still.** The hierarchy, cameras, background, fog, lights, layers, alpha factors,
    `--flatten`. *Done when* `check_m3g.py` passes and a sample of the corpus looks right in
    `--view`.
18. **M3G, moving.** *Done when* rigid meshes have no skin, sprites' nodes move, and the 61 files
    that lost precision and the 18 with a non-uniform scale are checked.
19. **M3G, sprites.** *Done when* the 47 files place theirs, and issue 328 closes.
20. **Unity, still**, and 21. **moving.** `check.sh` type-checks them, but only the user can run
    them, in the Unity project: hand over what to export and what to look for. *Done when*
    `make_pack.py --view` shows what Unity does.

Then this file goes, its lasting rules in `lib/sr_3d_scene/AGENTS.md`.

## Not now

- **Lights** (issue 360): several, omni and spot, ambient apart from materials.
- **Level of detail** (issue 361): a group's children by resolution.
- **Group bounds** (issue 362), to cull a subtree at once.
- **Animation events** (issue 363): ids on a clip's keys.
- **A sprite's size from its node's scale** (issue 364).
- **Opaque parts front to back** (issue 365), and **a mesh of several parts prepared once**
  (issue 366), if they measure.
- Ruin Dash built from scenes, if it reads better than the code it replaces.

## Decided

- A header of its own, `sr_3d_scene.h`, for 3D alone: sr_3d stays a renderer, and a 2D graph would
  be a design of its own.
- Names say what is live: `sr_3d_world_*` is, `sr_3d_world_node_*` what acts on one node, and the
  rest is read-only: `sr_3d_scene_t`, `sr_3d_prefab_*` for a whole prefab and what spans its nodes,
  as an animation does, and `sr_3d_node_*` for one stored node and what concerns one. A prefab is a
  template: an instance is a copy that keeps no edits against it.
- A prefab is nodes and animations; a scene is a prefab with a camera, fog and clear; both
  instantiate into one world, so blended parts sort across everything in it.
- The tree's links (parent, first child, next sibling) are the world's nodes', so nodes can be
  added, removed and reparented. Prefabs hold only parents.
- Chunks found through a table, never moved, rather than arrays that double and copy.
- Handles of an index and a generation, a world's own. A prefab gives indices, which
  `sr_3d_world_instance_node()` turns into handles. An instance's nodes are a run of consecutive
  indices.
- Scopes now, in picking too. Picking now.
- No mesh is split for drawing: ordering is the renderer's, by parts of a node.
- The draw order is links in the nodes, sorted anew each draw, rather than a pool of parts kept
  sorted: no allocation to fail as nodes are added, a bounded worst case, and materials can change
  layer or kind at any time.
- Layers on materials and sprites, not nodes.
- A node can hang from a bone of its parent's skin.
- A stored field left 0 is its default, which reserves a prefab's node 0.
- `sr_3d_clear()` stretches its image. The queue's groups each hold a camera, a light and a
  z-buffer clear.
- Events are read from each animator, not returned merged by advance.
