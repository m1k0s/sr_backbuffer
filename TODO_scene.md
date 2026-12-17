# Scene graph

The design for issue 327: nodes that place meshes, sprites, cameras and lights, clips of their
transforms, and asset packs that hold them. It is shaped by a simplified Unity scene (GameObject,
Transform, MeshRenderer, Camera, Light, clips on transforms), exported from Unity, with M3G a
second importer. An editor is out of scope.

Status: agreed; Decided, at the end, lists the choices.

## What the caller writes

### Before

A game places every mesh itself, with its own transforms and animators, and passes the camera,
light and fog to each draw (as Ruin Dash does):

```c
// Once:
sr_assets_t* forest = sr_assets_load(file.data, file.size, allocator);
const sr_3d_mesh_t* fence = (const sr_3d_mesh_t*)sr_assets_get(forest, SR_ASSETS_TYPE_MESH, FOREST_MESH_FENCE);
const sr_3d_mesh_t* mill = (const sr_3d_mesh_t*)sr_assets_get(forest, SR_ASSETS_TYPE_MESH, FOREST_MESH_MILL);
sr_3d_animator_init(&mill_animator, mill->clips, mill->clips_count, 0);   // the sails, a one-bone skin
camera.transform = ...; sr_3d_perspective_init(&camera.projection, ...);
light.transform = ...; light.color = ...;

// Each frame:
sr_3d_animator_advance(&mill_animator, seconds);
sr_3d_animator_pose(&mill_animator, &pose);
sr_3d_clear(backbuffer, z_buffer, SKY_COLOR);
for (uint32_t i = 0; i < FENCE_COUNT; ++i)
{
    sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &light, fence, NULL, &fence_models[i], .fog = &fog);
}
sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &light, mill, &pose, &mill_model, .fog = &fog);
sr_3d_draw_sprites(backbuffer, z_buffer, &camera, trees, tree_count, .fog = &fog);
```

Where things are lives in code, an M3G file's layout and its cameras and lights are dropped, and
animated meshes travel as skins (see Why).

### After

```c
// Once:
sr_assets_t* forest = sr_assets_load(file.data, file.size, allocator);
const sr_3d_scene_t* scene = (const sr_3d_scene_t*)sr_assets_get(forest, SR_ASSETS_TYPE_SCENE, FOREST_SCENE_FOREST);
sr_3d_scene_instance_t* world = sr_3d_scene_instance_create(scene, allocator);
const uint32_t player = sr_3d_scene_find(scene, sr_assets_hash("player"));
sr_3d_scene_play(world, 0, FOREST_SCENE_FOREST_CLIP_WIND, 0, SR_3D_PLAY_FROM_START);

// Each frame:
sr_3d_scene_advance(world, seconds);               // clips into the nodes' placements
world->placements[player].position[0] += step;  // the game moves what it owns
sr_3d_scene_draw(world, backbuffer, z_buffer);     // clears to the scene's background, then
                                                // draws every visible node in order
sr_display_wait(display);
draw_hud(backbuffer);
sr_display_present(display);

// Unloading:
sr_3d_scene_instance_destroy(world);
sr_assets_unload(forest);
```

Optional arguments, by name as the draw calls take them:

```c
sr_3d_scene_draw(world, backbuffer, z_buffer, .camera = &orbit_camera);  // the game's own camera
sr_3d_scene_draw(world, backbuffer, z_buffer, .run = &sr_run_serial);
```

Drawing more with what the scene drew with, after it:

```c
sr_3d_draw_mesh(backbuffer, z_buffer, &world->camera, &world->light, hero, &pose, &model, .fog = scene->fog);
```

A sword in a running character's hand: a node in the scene that hangs from the hand's bone (see
Bones), so it follows the pose wherever the game drives it. The game plays the run and shows
the sword it holds:

```c
// Once:
const uint32_t hero = sr_3d_scene_find(scene, sr_assets_hash("hero"));
const uint32_t sword = sr_3d_scene_find(scene, sr_assets_hash("hero/sword"));
const uint32_t axe = sr_3d_scene_find(scene, sr_assets_hash("hero/axe"));
sr_3d_animator_init(&hero_animator, hero_mesh->clips, hero_mesh->clips_count, HERO_CLIP_RUN);

// Each frame:
sr_3d_scene_advance(world, seconds);
sr_3d_animator_advance(&hero_animator, seconds);
sr_3d_animator_pose(&hero_animator, &world->poses[hero]);   // the game's own pose
world->visible[sword] = holding == WEAPON_SWORD;
world->visible[axe] = holding == WEAPON_AXE;
sr_3d_scene_draw(world, backbuffer, z_buffer);              // the sword in the hand, posed
```

Where the weapon is a node's, it is ordered, lit, fogged, faded and picked with the scene. A
weapon the scene doesn't hold is drawn by the game after the scene, placed by the hand's world
transform:

```c
sr_3d_transform_t hand;
sr_3d_scene_node_transform(world, hero, &hand);                     // the character's node
sr_3d_transform_t bone;
sr_3d_skin_bone_transform(hero_mesh, &world->poses[hero], HERO_BONE_HAND_R, &bone);
sr_3d_transform_multiply(&hand, &hand, &bone);
sr_3d_draw_mesh(backbuffer, z_buffer, &world->camera, &world->light, bow, NULL, &hand, .fog = scene->fog);
```

Picking, through the camera and nodes of the last draw:

```c
sr_3d_hit_t hit;
const uint32_t node = sr_3d_scene_pick(world, SR_3D_SCENE_SCOPE_ALL,
    SR_INT32_TO_FIXED(touch->x), SR_INT32_TO_FIXED(touch->y), &hit);
if (node == door) { open_door(); }
```

A scene can also be a `const` struct in a header, as meshes are, with no pack.

## Where it lives

A new single header, `lib/sr_3d_scene/sr_3d_scene.h`, which includes `sr_3d.h` alone.
`sr_assets.h` includes it to load scenes. `sr_3d.h` stays a renderer of meshes and sprites,
unaware of nodes. `SR_3D_SCENE_IMPLEMENTATION` is defined in one file of `apps/shared/`, as the
others are.

## The scene: what is stored

Read-only, so it can be in PROGMEM or a pack. Sizes in the comments are the pack's records.

```c
#define SR_3D_SCENE_NONE 0xffff            // A node index that is no node.
#define SR_3D_SCENE_SCOPE_ALL 0xffffffffu  // Every scope bit: a node's, camera's and light's default.

#define SR_3D_SCENE_NODE_GROUP 0           // sr_3d_scene_node_t::kind: places its children alone.
#define SR_3D_SCENE_NODE_MESH 1            // object: const sr_3d_mesh_t*.
#define SR_3D_SCENE_NODE_SPRITE 2          // object: const sr_3d_sprite_t*.
#define SR_3D_SCENE_NODE_CAMERA 3          // object: const sr_3d_scene_camera_t*.
#define SR_3D_SCENE_NODE_LIGHT 4           // object: const sr_3d_scene_light_t*.

#define SR_3D_SCENE_HIDDEN 1               // sr_3d_scene_node_t::flags: it and its subtree aren't drawn.
#define SR_3D_SCENE_UNPICKABLE 2           // Neither it nor its subtree is picked.

#define SR_3D_SCENE_NO_BONE 0xff           // sr_3d_scene_node_t::bone: hangs from its parent.

typedef struct
{
    sr_3d_placement_t placement;        // In its parent's space, or the scene's for a root.
    const void* object;                 // What it holds, by kind; NULL for a group.
    uint32_t id;                        // sr_assets_hash() of its name, or 0 for none.
    uint32_t scope;                     // Which cameras draw it and lights light it: their scope
                                        // shares a bit with it. Every bit by default.
    uint16_t parent;                    // A node before it, or SR_3D_SCENE_NONE for a root.
    uint16_t descendants;               // How many nodes are below it, down to the leaves, not
                                        // only its children: the ones right after it, so
                                        // index + descendants is its subtree's last (see Depth
                                        // first). 0 for a leaf.
    uint16_t frame;                     // A sprite's frame of its sheet.
    uint16_t animation;                 // A skinned mesh's: the scene animation whose clip and
                                        // time pose its skin, or SR_3D_SCENE_NONE (see Animation).
    uint8_t bone;                       // The bone of its parent's skin it hangs from, or
                                        // SR_3D_SCENE_NO_BONE (see Bones).
    uint8_t kind;                       // SR_3D_SCENE_NODE_*.
    uint8_t flags;                      // SR_3D_SCENE_HIDDEN, SR_3D_SCENE_UNPICKABLE.
    uint8_t alpha;                      // Its alpha factor, 255 for opaque (see Fades).
} sr_3d_scene_node_t;

typedef struct
{
    sr_fixed_t fovy;                    // Perspective: its vertical field of view in degrees.
                                        // Orthographic: the height it sees in world units. The
                                        // aspect is the viewport's, at each draw.
    sr_fixed_t near;
    sr_fixed_t far;
    uint8_t type;                       // SR_3D_PROJECTION_PERSPECTIVE or _ORTHOGRAPHIC.
    uint32_t scope;
} sr_3d_scene_camera_t;

#define SR_3D_SCENE_LIGHT_AMBIENT 0
#define SR_3D_SCENE_LIGHT_DIRECTIONAL 1
#define SR_3D_SCENE_LIGHT_OMNI 2
#define SR_3D_SCENE_LIGHT_SPOT 3

typedef struct
{
    sr_3d_color_t color;                // Its intensity multiplied in.
    sr_fixed_t attenuation[3];          // Omni and spot: constant, linear and quadratic (M3G's).
    sr_fixed_t spot_angle;              // Spot: half its cone's angle in degrees.
    sr_fixed_t spot_exponent;           // Spot: how it falls off towards the cone's edge.
    uint32_t scope;
    uint8_t type;                       // SR_3D_SCENE_LIGHT_*.
} sr_3d_scene_light_t;

#define SR_3D_SCENE_TRANSLATION 0          // sr_3d_scene_channel_t::property: 3 sr_fixed_t.
#define SR_3D_SCENE_ROTATION 1             // 4 values, sr_3d_quaternion_t's 2.30.
#define SR_3D_SCENE_SCALE 2                // 3 sr_fixed_t.
#define SR_3D_SCENE_VISIBLE 3              // 1: 0 hides, held, not blended.
#define SR_3D_SCENE_ALPHA 4                // 1: 0 to 255, blended.
#define SR_3D_SCENE_FRAME 5                // 1: a sprite's frame, held, not blended.

typedef struct
{
    uint16_t node;
    uint8_t property;                   // SR_3D_SCENE_TRANSLATION ... SR_3D_SCENE_FRAME.
    uint8_t reserved;
} sr_3d_scene_channel_t;

// Clips of many channels sharing their key frames' times: a key frame holds every channel's
// values one after another, values_count int32_t, as a skin's key frame holds every bone.
typedef struct
{
    const sr_3d_scene_channel_t* channels;
    const int32_t* frames;              // frames_count * values_count values.
    const sr_3d_animation_clip_t* clips;// Runs of the frames, as a mesh's clips are of its skin's.
    uint16_t channels_count;
    uint16_t values_count;
    uint16_t frames_count;
    uint16_t clips_count;
} sr_3d_scene_animation_t;

#define SR_3D_SCENE_CLEAR_NONE 0           // sr_3d_scene_t::clear: neither; the caller clears.
#define SR_3D_SCENE_CLEAR_Z_BUFFER 1       // The z-buffer alone, to draw over what is drawn.
#define SR_3D_SCENE_CLEAR_COLOR 2          // The z-buffer and background_color, with
                                           // background_image scaled over it if there is one.

typedef struct
{
    const sr_3d_scene_node_t* nodes;       // Parents before their children.
    const sr_3d_scene_animation_t* animations;
    const sr_backbuffer_t* background_image;
    const sr_3d_fog_t* fog;             // Every mesh and sprite's, or NULL for none.
    uint16_t nodes_count;
    uint16_t animations_count;
    uint16_t camera;                    // The camera node drawn through, or SR_3D_SCENE_NONE.
    uint8_t clear;                      // SR_3D_SCENE_CLEAR_*.
    uint8_t background_color[3];
} sr_3d_scene_t;
```

- **One object a node.** A Unity GameObject with a MeshRenderer and a Light becomes two nodes,
  the light a child at the identity. M3G's Mesh, Sprite3D, Camera, Light and Group are already
  one each.
- **Depth first**, checked at load: the nodes are in the order a depth-first walk meets them,
  each followed by its subtree, `descendants` nodes. So parents come before children and world
  transforms are one pass in index order, with no recursion and no stack; a subtree is a run of
  indices, skipped in one step, as drawing skips a hidden one. Importers walk the hierarchy and
  write nodes as they meet them, which is this order.
  ```c
  // Every node, depth first: index order is the walk. A hidden subtree is skipped whole.
  for (uint32_t i = 0; i < scene->nodes_count; ++i)
  {
      const sr_3d_scene_node_t* node = &scene->nodes[i];
      if (!world->visible[i])
      {
          i += node->descendants;
          continue;
      }
      visit(world, i);
  }

  // A node's children: each child's subtree follows it, so the next child is past it.
  const uint32_t last = n + scene->nodes[n].descendants;
  for (uint32_t child = n + 1; child <= last; child += 1u + scene->nodes[child].descendants)
  {
      visit(world, child);
  }

  // A node's depth, for an outline: its ancestors, walked up.
  uint32_t depth = 0;
  for (uint32_t p = scene->nodes[i].parent; p != SR_3D_SCENE_NONE; p = scene->nodes[p].parent) { ++depth; }
  ```
- **The background and fog are the scene's**, as M3G's World holds one Background and Unity's
  RenderSettings one fog. M3G's fog is per appearance: the importer takes the one most meshes
  use and warns about the rest.
- **Ids.** `sr_3d_scene_find(scene, id)` walks the nodes for an id, once, as the caller looks up
  assets once. The pack's ids header gives the names as constants.

## The instance: what changes

```c
typedef struct
{
    const sr_3d_scene_t* scene;
    sr_3d_placement_t* placements;      // Each node's, the caller's to change. Advance writes
                                        // the channels its clips animate.
    uint8_t* visible;                   // Each node's: 0 hides it and its subtree.
    uint8_t* alpha;                     // Each node's alpha factor.
    uint16_t* frames;                   // Each sprite node's frame.
    sr_3d_pose_t* poses;                // Each node's skin pose: a skinned mesh's.
    sr_3d_animator_t* animators;        // One a scene animation, the caller's to change as any
                                        // animator (speed, paused).
    sr_3d_transform_t* world;           // Each node's world transform, as the last draw made it.
    sr_3d_camera_t camera;              // What the last draw drew through and lit with.
    sr_3d_light_t light;
    // The library's: the draw list, the sprites' instances.
} sr_3d_scene_instance_t;

sr_3d_scene_instance_t* sr_3d_scene_instance_create(const sr_3d_scene_t* scene, sr_allocator_t allocator);
void sr_3d_scene_instance_destroy(sr_3d_scene_instance_t* instance);
void sr_3d_scene_instance_reset(sr_3d_scene_instance_t* instance);    // Back to the scene as stored.
uint32_t sr_3d_scene_find(const sr_3d_scene_t* scene, uint32_t id);
void sr_3d_scene_play(sr_3d_scene_instance_t* instance, uint32_t animation, uint32_t clip,
                   sr_fixed_t blend_seconds, uint32_t flags);   // sr_3d_animator_play() on it.
void sr_3d_scene_advance(sr_3d_scene_instance_t* instance, sr_fixed_t seconds);
void sr_3d_scene_node_transform(const sr_3d_scene_instance_t* instance, uint32_t node, sr_3d_transform_t* transform);
void sr_3d_scene_draw_with_args(sr_3d_scene_instance_t* instance, sr_backbuffer_t* backbuffer,
                             sr_3d_z_buffer_t* z_buffer, sr_3d_scene_draw_args_t args);
#define sr_3d_scene_draw(instance, backbuffer, ...) ...   // .z_buffer, then .camera, .run
uint32_t sr_3d_scene_pick(const sr_3d_scene_instance_t* instance, uint32_t scope, sr_fixed_t x, sr_fixed_t y, sr_3d_hit_t* hit);
```

- **Several instances of one scene** each have their own state: a prop placed twice, two
  players. The scene is shared. A root's placement places the whole instance.
- **`sr_3d_scene_advance()`** advances every animator, then writes the channels of its pose into
  the placements, visibility, alpha and frames, and sets the poses of skinned meshes that follow
  an animation. A channel no clip animates is the caller's alone. The caller writes after
  advancing and playing, and before drawing.
- **Events** are each animator's, in its `events` as `sr_3d_animator_advance()` leaves them, so
  they say which animation they came from; ORed together they wouldn't. The caller reads them,
  and `sr_3d_animator_passed()` and `sr_3d_animator_finished()`, on `animators[a]`; the ids
  header names the animations:
  ```c
  sr_3d_scene_advance(world, seconds);
  if (world->animators[FOREST_ANIMATION_DOOR].events & SR_3D_ANIMATOR_FINISHED)
  {
      sr_3d_scene_play(world, FOREST_ANIMATION_DOOR, FOREST_CLIP_DOOR_CLOSED, 0, SR_3D_PLAY_FROM_START);
  }
  if (sr_3d_animator_passed(&world->animators[FOREST_ANIMATION_MILL], SAIL_AT_TOP)) { play_creak(); }
  ```
- **`sr_3d_scene_play()`** writes that animation's channels and skin poses at once, so a clip
  played on an event shows this frame, as a bare animator's play between advance and pose does;
  without that, a cut would show a frame late.
- **`sr_3d_scene_draw()`** makes the world transforms, then draws (see Drawing). They and the
  camera and light stay readable until the next draw.
- **`sr_3d_scene_node_transform()`** walks a node's parents from the current placements and
  poses, bones included, for a node wanted before the draw, as a camera that follows a player
  is.
- **`sr_3d_scene_pick()`** meets the ray through a point of the last draw's camera with every
  visible, pickable mesh and sprite node whose scope shares a bit with the scope given
  (`sr_3d_pick_mesh()`, `sr_3d_pick_sprite()`), and returns the nearest, or
  `SR_3D_SCENE_NONE`. The scope is M3G's `pick(scope, ...)` and Unity's raycast layer mask: the
  enemies alone, or everything but the terrain. `SR_3D_SCENE_SCOPE_ALL` (every bit) reaches
  every node, and the camera's scope what it drew. A scope rather than a flag: whether a node
  can be picked at all is its own (`SR_3D_SCENE_UNPICKABLE`), what a pick looks for the caller's.

## Drawing

`sr_3d_scene_draw()` is a run of the calls a caller makes now, so deferral, banding, threads and
recording are unchanged:

1. **World transforms**, in index order: `world[i] = world[parent] * placement[i]`, or for a
   node on a bone `world[parent] * bone * placement[i]`, the bone's transform in its parent's
   pose (`sr_3d_skin_bone_transform()`). A hidden subtree is skipped whole. A node is
   drawn when it and its ancestors are visible, its scope meets the camera's, and its alpha
   product isn't 0.
2. **The camera**: `.camera`, or the scene's camera node's world transform less its scale, and
   its projection at the viewport's aspect. Without either, nothing is drawn (asserted).
3. **The light**: the first directional light node whose scope meets the camera's, or black,
   which leaves the materials' ambient (see Lights).
4. **The clear**, as the scene's `clear` says: `sr_3d_clear()` to the colour and image, or of
   the z-buffer alone (below), or none.
5. **Order** (below), then `sr_3d_draw_mesh()` for each part of a mesh node and one
   `sr_3d_draw_sprites()` for each run of sprite nodes next to each other in the order, with the
   scene's fog. Every draw has the same z-buffer, camera and light, so a display queues them as
   one group.

What it allocates: nothing per frame. `sr_3d_scene_instance_create()` takes one block for the
arrays above, the draw list (a node index, its submeshes and a sort key a part) and the sprites'
instances: about 110 bytes a node, 9 KB for 80 nodes. sr_3d copies each draw's camera, light,
model, pose and sprites as it defers them, so the instance reuses its arrays the next frame.
The meshes, materials, textures, the fog and the background image must stay until the frame is
presented, as they are in a pack.

### Order

M3G 2.0's, which the corpus needs (issue 326's notes). Ordering is the renderer's: the scene
is laid out as the game sees it, a node a GameObject, and no mesh is split to suit the order.

The draw list holds parts, not nodes. A part is a mesh node's submeshes of one layer and one
kind, opaque or blended, found from their materials at instance creation. Most meshes are one
part. A car body with glass windows is one node and two parts, the body opaque and the glass
blended, so a tree behind the car is drawn before the glass and seen through it.

1. By layer, lowest first: a submesh's material's, a sprite's own (see Decided).
2. Within a layer, opaque before blended. A part is blended when its materials blend
   (`transparency`, `SR_3D_BLEND_ADD`, an alpha pixmap), and every part of a node that fades.
3. Blended ones back to front by the view-space z of their node's origin: one key a node, not a
   triangle. Sprites alike: a keyed sprite is opaque, an alpha or additive one blended.
4. Ties in node order, then submesh order: the sort is stable, so the regression hashes are the
   same everywhere. An insertion sort, which a frame much like the last makes nearly linear,
   needs no memory.

A part is drawn by `sr_3d_draw_mesh()` with a new `sr_3d_draw_mesh_args_t::submeshes`, a mask of
the submeshes to draw from `submeshes_first`, 0 for all: a test a submesh, nothing per triangle.
A mesh of parts transforms its vertices once a part, a cost only where its submeshes differ. If
that measures, sr_3d can prepare a mesh once and place each part's triangles in its own segment,
inside the library (a follow-up).

Opaque parts keep node order. Front to back might save pixels on the ESP32; that is measured
there, not assumed (a follow-up).

Several instances drawn one after another are each ordered alone: one's blended nodes don't
sort against another's.

### Fades

A node's alpha factor, its ancestors' multiplied in, is its draw's fade:
`sr_3d_draw_mesh_args_t::fade` = 1 - alpha, `sr_3d_sprite_instance_t::fade` = 255 - alpha.
`m3g_to_header.py` then stops baking constant alpha factors into materials' transparency and
sprites' images, and animated ones are kept rather than dropped.

### Lights

sr_3d lights with one directional light, and a material's ambient colour stands for ambient
light; the importers bake the scene's ambient lights into it. The scene stores every M3G and
Unity light (ambient, directional, omni, spot) so packs need not change when sr_3d lights more,
but draws only as above. Lighting with several lights, omni and spot ones, and an ambient light
apart from the material are a renderer issue of their own (to file), whose cost is in the
triangle loop (`lib/sr_3d/AGENTS.md`).

### The background image

`sr_3d_clear()`'s image must be the backbuffer's size, which a pack's image isn't, and staging
one the display's size costs 434 KB at 466x466. Drawing it with `sr_draw_image()` after the
clear would draw the deferred clear at once, before `sr_display_wait()`, and lose preparing
while the last frame is sent. So `sr_3d_clear_args_t::image` takes any size, drawn scaled to the
scissor as `sr_draw_image()` scales, still deferred: a change to sr_3d whose pixels are the same
for today's callers, who pass the backbuffer's size. M3G's crop and repeat become an image of
the crop, as a sprite's crop does.

### Clearing the z-buffer alone

`SR_3D_SCENE_CLEAR_Z_BUFFER` draws a scene over what is drawn: a second scene over the first,
such as a held weapon or a 3D HUD that the world mustn't hide, or a scene over a 2D background.
It is Unity's Depth only clear, and M3G's Background with its colour clear off and its depth
clear on.

```c
sr_3d_scene_draw(world, backbuffer, z_buffer);     // SR_3D_SCENE_CLEAR_COLOR
sr_3d_scene_draw(weapon, backbuffer, z_buffer);    // SR_3D_SCENE_CLEAR_Z_BUFFER: over the world
sr_display_wait(display);                          // prepares both while the last frame is sent
```

Today the second scene would cost the overlap with the last frame's send: `sr_3d_z_buffer_clear()`
and `sr_3d_clear()` draw the meshes already queued with the z-buffer first, and so does a draw
with another camera or light, as the queue holds one of each. Either would draw the first scene
before `sr_display_wait()`. So in sr_3d:

- A deferred clear of the z-buffer alone,
  `sr_3d_clear(backbuffer, z_buffer, 0, .z_buffer_only = true)`, its colour ignored.
- The queue's groups each hold their camera and light, and may start with a clear, not only
  the first. Preparing doesn't read the z-buffer, so every group still prepares at
  `sr_display_wait()`; drawing clears each band's rows between them.

Any caller drawing several 3D passes into a frame, with or without scenes, gains the same.

### Bones

A skin's bones aren't nodes: a key frame holds each bone's transform from the mesh at rest, so
there is no skeleton to walk (`sr_3d_skin_t`). A node can still hang from one: its parent is the
skinned mesh's node and `bone` the bone, so it follows the pose, whoever sets it, as a sword in
a running character's hand does (the example in What the caller writes). The transform between
is `sr_3d_skin_bone_transform()`'s, so the sword is placed as it was modelled against the mesh
at rest.

- **Unity**: a GameObject under a bone's Transform, such as a weapon parented to the hand,
  becomes a child of the SkinnedMeshRenderer's node on that bone, placed as Unity places it from
  the bone. The bones' own GameObjects aren't nodes: their animation is the skin's.
- **M3G**: a node in a SkinnedMesh's skeleton group, under a bone's node, alike.
- A game that holds one of several weapons has a node for each, under the hand, and shows the
  one it holds (`visible`). A weapon the scene doesn't hold, the game draws itself after the
  scene, placed by the same transforms.

## Animation

- **A scene animation is one animator's**: its channels, key frames and clips. Unity has an
  Animator a GameObject, which becomes an animation of the channels under it, so a door and a
  fan play apart. M3G plays the whole file on world time, which becomes one animation.
- **Clips are `sr_3d_animation_clip_t`** over the animation's key frames, and the animator is
  `sr_3d_animator_t`, unchanged: play, blend into another clip, speed, pause, events.
- **Values**: translations and scales are `sr_fixed_t`, rotations 2.30 as `sr_3d_quaternion_t`,
  blended by `sr_3d_linear_interpolate()` and `sr_3d_quaternion_interpolate()`. Visibility and
  frames step. A channel is one property of one node, so a node only turning stores 4 values a
  key frame. 16-bit values, as skins have, would halve it at a loss of range: not until a scene
  needs it.
- **A skinned mesh's skin** follows the animation its node names: its pose is the same clip
  index of its mesh's clips at the animator's time, so M3G's SkinnedMesh plays in step with the
  scene as now. With `SR_3D_SCENE_NONE` the caller sets the node's pose, as a game drives a
  character today.
- **Events** (M3G 2.0's `findAnimationEvents`): an id on a key, found by the span the last
  advance covered. Not now: the pack's clip record grows at its end when they come.

## Pack records

A new type, `SR_ASSETS_TYPE_SCENE = 7`, so packs of today still load and the format's version
stays. Its record points to arrays in the pack, as a mesh's points to its submeshes:

```c
typedef struct
{
    uint32_t nodes_offset;          // nodes_count sr_assets_file_node_t.
    uint32_t cameras_offset;        // sr_assets_file_camera_t, which nodes index.
    uint32_t lights_offset;         // sr_assets_file_light_t.
    uint32_t animations_offset;     // sr_assets_file_animation_t.
    uint32_t background_texture;    // A texture's index, or SR_ASSETS_NONE.
    int32_t fog_near;               // The fog, with fog_color, when fog_far isn't 0.
    int32_t fog_far;
    uint16_t nodes_count;
    uint16_t cameras_count;
    uint16_t lights_count;
    uint16_t animations_count;
    uint16_t camera;                // A node's index, or 0xffff.
    uint8_t clear;
    uint8_t background_color[3];
    uint8_t fog_color[3];
    uint8_t reserved[3];
} sr_assets_file_scene_t;           // 48 bytes

typedef struct
{
    int32_t position[3];
    int32_t rotation[4];            // 2.30.
    int32_t scale[3];
    uint32_t object;                // By kind: a mesh's, sprite's, camera's or light's index.
    uint32_t id;
    uint32_t scope;
    uint16_t parent;
    uint16_t descendants;
    uint16_t frame;
    uint16_t animation;
    uint8_t bone;
    uint8_t kind;
    uint8_t flags;
    uint8_t alpha;
} sr_assets_file_node_t;            // 64 bytes

// An animation: its channels and key frames in the pack, its clips a run of the clips' section
// named "<scene>/<clip>", as a mesh's are "<mesh>/<clip>".
typedef struct
{
    uint32_t channels_offset;
    uint32_t frames_offset;
    uint32_t first_clip;
    uint16_t channels_count;
    uint16_t values_count;
    uint16_t frames_count;
    uint16_t clips_count;
} sr_assets_file_animation_t;       // 20 bytes
```

Cameras and lights are records of their own types inside the scene record's arrays, as
`sr_3d_scene_camera_t` and `sr_3d_scene_light_t`. Load checks, as for every pack: depth-first
order (a parent before its child, and each subtree within its parent's descendants), an object
in its section and of its kind, a bone under its parent's skin's bones_count, a sprite's frame
in its sheet, a channel's node and property, its values summing to `values_count`, the frames'
extent, the clips within the frames, a skinned node's animation and its mesh's clips, a
camera's projection. The writer takes
an `sr_3d_scene_t` entry and writes what its nodes point to once, as for meshes.

## Importers

**`m3g_to_header.py`** writes a scene a file, beside the meshes and sprites it writes now:

- A Mesh in its node's space, not flattened into the root's: a mesh used by several nodes is
  written once. A rigid animated mesh's node animation becomes channels, not a one-bone skin,
  which keeps its positions' precision (61 files lost 3 or more bits) and non-uniform scale
  (18 files).
- Sprites placed by their nodes, their crop animation as frames where crops step on a grid
  (issue 328).
- Cameras (192 files), the active one the scene's; backgrounds (190, 41 with an image); fog
  (14); lights, all kept, directional drawn.
- Layers from appearances, onto their materials and sprites. A mesh is never split: one Mesh,
  one node, whatever its submeshes' layers and blending.
- Alpha factors on nodes, not baked (see Fades).
- `--flatten` keeps today's output, for a caller without scenes.

**`MeshExporter.cs`**: Assets > Export Scene... writes the selected root GameObjects as a scene
into the pack, with every mesh, sprite and material they use: Transforms mirrored to
right-handed as meshes are (`ToRightHanded`), a camera's and a light's +z forward becoming
-z; Camera (field of view, orthographic size, near, far, background colour, culling mask);
Light (directional, point as omni, spot; area dropped with a warning); RenderSettings' linear
fog and ambient light; each Animator's clips sampled on its Transforms, as skins' are; a
GameObject's layer as its scope bit (`1 << layer`), a camera's and a light's culling mask as
theirs; a material's render queue, less its queue's base (Geometry+1 is 1), as its layer.

**`make_pack.py`** packs scene headers, and `--view` draws a pack's scene through its camera.

## Tests

- `apps/demo/tests_scene_graph.c`: a scene built in C: a hierarchy with non-uniform scale under
  rotation, a mesh used by two nodes, a hidden subtree, scopes, opaque and blended meshes and
  sprites on two layers, a node whose mesh has an opaque and a blended part, a fade, picks by
  scope, an animation of two clips blending, a skinned mesh following it. In `check.c` at 1, 3
  and 8 bands, which must match.
- `tests_3d_assets.c`: the same scene written to a pack and loaded draws the same pixels, in
  `pixel888` too.
- A damaged scene record (a parent after its child, a channel past its node) doesn't load.
- The perf suite times a scene of the corpus's size on the ESP32 against the same meshes drawn
  by hand: the scene's own cost (transforms, sort) is the difference, expected under 2% of the
  frame.

## Steps

1. `sr_3d_scene.h` with scenes as C structs, the instance, advance, draw and pick;
   `.submeshes` and layers in sr_3d; `sr_3d_clear`'s scaled image; the queue's groups each with
   their camera, light and a deferred z-buffer clear; the demo test and `check.c`.
2. The pack type, its checks and the writer; `make_pack.py`.
3. `m3g_to_header.py` writes scenes; issue 328's sprites with it; the fade baking undone.
4. `MeshExporter.cs` exports scenes.
5. Ruin Dash's level built from scenes, if it reads better than the code it replaces.

## Not now

- **Lights** (issue 360): several, omni and spot, ambient apart from materials, in sr_3d.
- **Level of detail** (issue 361, M3G 2.0's): a group's children by resolution, chosen per
  frame, with hysteresis, maybe cross-faded by fade. A node field and a group kind, added at the
  record's end.
- **Group bounds** (issue 362): a sphere or box per group to cull a subtree at once; bounds cull
  drawing, picking and LOD, never collision.
- **Animation events** (issue 363), as above.
- **A sprite's size from its node's scale** (issue 364): `sr_3d_sprite_instance_t` has no size,
  so a sprite's size is its record's, and animated scale doesn't change it.
- **Opaque front to back** (issue 365), if it measures faster.
- **A mesh of several parts prepared once** (issue 366), if transforming it once a part
  measures.

## Decided

- `sr_3d_scene_t` in a header of its own, `lib/sr_3d_scene/sr_3d_scene.h`: sr_3d stays a
  renderer, and apps without scenes build none of it. It holds 3D alone.
- Scope masks now: 4 bytes a node and one AND each, and Unity's layers and culling masks map
  onto them. Picking takes one too.
- `sr_3d_clear` takes an image of any size and stretches it to the scissor.
- Several animations a scene, one a Unity Animator.
- Picking in the first step.
- A node can hang from a bone of its parent's skin (`bone`), as a weapon in a hand: bones stay
  out of the node tree, as a skin has no skeleton.
- No mesh is split for drawing: a node is the game's, and ordering, by parts of a node, the
  renderer's.
- The queue's groups each hold their camera, light and a z-buffer clear, so a second scene
  keeps preparing overlapped with the send.

- A layer is on `sr_3d_material_t` and `sr_3d_sprite_t`, where M3G (the Appearance) and Unity
  (a material's render queue) hold it: an `int8_t layer`, -63 to 63, 0 by default, which
  sr_3d's own draw calls don't read: it is the order a scene draws them in. The pack's material
  record takes it in a reserved byte, which older packs hold as 0; the sprite record grows by 4
  bytes at its end.
