// SPDX-License-Identifier: Zlib
// Copyright (c) 2026 Michael Steliaros. The licence is at the end of this file.

#ifndef SR_3D_SCENE_H_
#define SR_3D_SCENE_H_

#include "sr_3d.h"
#include <assert.h>
#include <stddef.h>
#include <stdint.h>

// Released with one version of sr_backbuffer.h, this one's: a copy from another release may not
// match it.
#if SR_BACKBUFFER_VERSION != 0x010000
#error "sr_3d_scene.h needs the sr_backbuffer.h of its own release, 1.0.0"
#endif

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *  @file sr_3d_scene.h
 *  A scene graph for sr_3d.h, in a single header: nodes that place meshes, sprites, cameras, lights
 *  and particles.
 *
 *  - **Prefabs** (sr_3d_prefab_t) are templates, read-only: the nodes and animations of a game
 *    element, such as a goblin, or of a whole environment.
 *  - **Scenes** (sr_3d_scene_t) combine an environment prefab with the camera, fog and clear
 *    settings used to draw it.
 *  - **Worlds** (sr_3d_world_t) hold nodes as the game changes them. A handle
 *    (sr_3d_world_node_handle_t) names a node of a world. A handle kept after its node has gone is
 *    caught rather than naming another node.
 *
 *  Names beginning with sr_3d_world_ refer to live data; the other types are read-only. Functions
 *  beginning with sr_3d_world_node_ act on one node. The other sr_3d_world_ functions act on a
 *  whole world or an instance.
 *
 *  - **The tree**: a prefab is instantiated (sr_3d_world_instantiate()) under any node of a world,
 *    as many times as needed. Nodes are added, removed, moved to other parents, walked and found.
 *  - **Places**: each node is placed in its parent's space, or on a bone of its parent's skin, to
 *    move with a hand. sr_3d_world_node_transform() gives where that puts it in the world.
 *  - **Animation**: an instance's nodes have animators of their own, which play the clips of its
 *    prefab's animations. sr_3d_world_advance() advances them and writes their animated values
 *    into the nodes before the game makes its own changes. An animation can also pose a skin.
 *  - **Materials**: nodes share their mesh's materials until one is given a copy of its own
 *    (sr_3d_world_node_unshare_material()), to recolour, fade or scroll a part of one instance.
 *    Animations change such copies, which their instances are made with.
 *  - **Lights and cameras**: likewise, a node shares its prefab's light or camera until it is given a
 *    copy of its own (sr_3d_world_node_unshare_light(), sr_3d_world_node_unshare_camera()), to
 *    flicker, change colour or zoom. Animations change a light's colour, and a camera's field of view
 *    and planes.
 *  - **Particles**: a node can hold an emitter (sr_3d_node_particles_t), for a torch's fire or an
 *    explosion. Its particles are advanced by sr_3d_world_advance() and drawn by sr_3d_world_draw(),
 *    in order with what else blends.
 *  - **Drawing**: sr_3d_world_draw() places a world's nodes and draws its meshes and sprites as one
 *    of its cameras sees them, with lighting, fog and fading. It orders them by layer, drawing
 *    opaque objects first, from front to back, and then blended objects from back to front. It can
 *    clear to a colour or image first, or draw over the existing contents.
 *  - **Picking**: sr_3d_world_pick() finds the node at a point of the last draw.
 *
 *  It needs sr_backbuffer.h and sr_3d.h. Define SR_3D_SCENE_IMPLEMENTATION before including it in
 *  exactly one file. A world's life:
 *  @code
 *  const uint32_t hand_slot = sr_3d_prefab_node_find(&goblin_prefab, HAND_SLOT_ID);    // every goblin's
 *  sr_3d_world_t* world = sr_3d_world_create(&level, allocator);
 *
 *  // A goblin at a place in the level, with a sword in its hand.
 *  const sr_3d_world_node_handle_t spawn = sr_3d_world_node_find(world, world->root, SPAWN_ID);
 *  const sr_3d_world_node_handle_t goblin = sr_3d_world_instantiate(world, &goblin_prefab, spawn);
 *  const sr_3d_world_node_handle_t hand = sr_3d_world_instance_node(world, goblin, hand_slot);
 *  const sr_3d_world_node_handle_t sword = sr_3d_world_instantiate(world, &sword_prefab, hand);
 *
 *  sr_3d_world_node_play(world, goblin, GOBLIN_CLIP_RUN, 0, SR_3D_PLAY_FROM_START);
 *
 *  // Each frame: the animations, then the game, then the draw.
 *  sr_3d_world_advance(world, seconds);
 *  sr_3d_world_node(world, goblin)->placement.position[0] += step;
 *  sr_3d_world_draw(world, display->backbuffer, z_buffer);
 *  sr_display_wait(display);
 *  draw_hud(display->backbuffer);
 *  sr_display_present(display);
 *
 *  // Detach the sword in place, then remove the goblin.
 *  sr_3d_world_node_reparent(world, sword, world->root, .in_place = true);
 *  sr_3d_world_node_remove(world, goblin);
 *
 *  sr_3d_world_destroy(world);
 *  @endcode
 */

/**
 *  How many nodes each of a world's blocks of memory holds: a power of two, up to 32768. A world
 *  allocates this many at a time, about 6 KB on the ESP32 at the default of 32. Set it the same
 *  in every file that includes this one.
 *  @ingroup sr_3d_scene_worlds
 */
#ifndef SR_3D_WORLD_CHUNK_NODES
#define SR_3D_WORLD_CHUNK_NODES 32
#endif

/**
 *  @defgroup sr_3d_scene_prefabs Prefabs and scenes
 *  The read-only templates that worlds are made from: nodes, what they hold, and a scene's camera,
 *  fog and background. A game writes them as const structs, or loads them from an asset pack
 *  (sr_assets.h).
 *  @{
 */

/** A scope with every bit set, so that it meets every scope but a live node's of 0. A stored scope of 0 is this one. */
#define SR_3D_NODE_SCOPE_ALL 0xffffffffu

/** sr_3d_node_t::kind: a group, which only places its children. It holds nothing. */
#define SR_3D_NODE_KIND_GROUP 0

/** sr_3d_node_t::kind: a mesh. It holds one of sr_3d_prefab_t::meshes, and a world's node a const sr_3d_mesh_t*. */
#define SR_3D_NODE_KIND_MESH 1

/** sr_3d_node_t::kind: a sprite. It holds one of sr_3d_prefab_t::sprites, and a world's node a const sr_3d_sprite_t*. */
#define SR_3D_NODE_KIND_SPRITE 2

/** sr_3d_node_t::kind: a camera. It holds one of sr_3d_prefab_t::cameras, and a world's node a const sr_3d_node_camera_t*. */
#define SR_3D_NODE_KIND_CAMERA 3

/** sr_3d_node_t::kind: a light. It holds one of sr_3d_prefab_t::lights, and a world's node a const sr_3d_node_light_t*. */
#define SR_3D_NODE_KIND_LIGHT 4

/** sr_3d_node_t::kind: particles. It holds one of sr_3d_prefab_t::particles, and a world's node a particle system of its own (sr_3d_world_node_particles()). */
#define SR_3D_NODE_KIND_PARTICLES 5

/** sr_3d_node_t::flags: the node starts hidden, and its subtree with it. It can still be picked, and costs each draw its placing, unless it is SR_3D_NODE_UNPICKABLE too. */
#define SR_3D_NODE_HIDDEN 1

/** sr_3d_node_t::flags: neither the node nor its subtree is picked. */
#define SR_3D_NODE_UNPICKABLE 2

/** sr_3d_node_t::flags: the node hangs from a bone of its parent's skin, sr_3d_node_t::bone. */
#define SR_3D_NODE_ON_BONE 4

/** sr_3d_node_t::flags: the node's skin is posed by one of the prefab's animations, sr_3d_node_t::animation. */
#define SR_3D_NODE_SKIN_POSED_BY_ANIMATION 8

/**
 *  A node of a prefab: its placement in its parent's space and, optionally, one thing it holds.
 *  To attach two things, such as a lamp's mesh and light, use two nodes and make one a child of the
 *  other.
 *  It is read-only, as its prefab is: a world's nodes are sr_3d_world_node_t.
 *
 *  Fields set to 0 take their default values, so a node need only set what it uses. For example, a
 *  node with only its kind and object set is drawn at its instance's placement, opaque and in every
 *  scope.
 *
 *  It has no pointers, so that an asset pack's nodes are read in place: what it holds is an index.
 *  Its layout is the packs' format (sr_assets.h).
 */
typedef struct
{
    sr_3d_placement_t placement;    ///< Where it is in its parent's space. One on a bone is placed in its parent's mesh's space, against the mesh at rest. A scale of all 0 is 1, and a rotation of all 0 is none.
    uint32_t id;                    ///< What a game finds it by, such as a hash of its name, or 0 for none. Ids needn't be unique.
    uint32_t scope;                 ///< Which cameras draw it, lights light it and picks reach it: those whose scope shares a bit with it. 0 for all (SR_3D_NODE_SCOPE_ALL).
    uint16_t object;                ///< What it holds: an index in the prefab's meshes, sprites, cameras, lights or particles, as its kind says. Ignored for a group.
    uint16_t parent;                ///< Its parent's index in the prefab, less than its own, or 0 for the instance's group.
    uint16_t frame;                 ///< A sprite's frame of its sheet.
    uint16_t animation;             ///< With SR_3D_NODE_SKIN_POSED_BY_ANIMATION, for a mesh with a skin: the prefab's animation that poses the skin (sr_3d_world_advance()). Its mesh has at least as many clips as the animation. 0 without the flag.
    uint8_t bone;                   ///< With SR_3D_NODE_ON_BONE, the bone of its parent's skin that it hangs from. 0 without the flag.
    uint8_t kind;                   ///< What it holds: SR_3D_NODE_KIND_GROUP (0) to SR_3D_NODE_KIND_PARTICLES.
    uint8_t flags;                  ///< SR_3D_NODE_HIDDEN, SR_3D_NODE_UNPICKABLE, SR_3D_NODE_ON_BONE and SR_3D_NODE_SKIN_POSED_BY_ANIMATION, or 0.
    uint8_t fade;                   ///< How far it is faded out, from 0 for opaque to 255 for invisible. Its ancestors fade it too: what each leaves of it is multiplied.
    uint32_t reserved;              ///< 0.
} sr_3d_node_t;

/**
 *  A camera that a node holds. The node places it: it looks down the node's -z axis, with +y up.
 *  The aspect isn't here, as it is the viewport's. Its layout is the asset packs' format, as
 *  sr_3d_node_t's is.
 */
typedef struct
{
    sr_fixed_t fovy;    ///< Perspective: the vertical field of view in degrees. Orthographic: the height it sees in world units.
    sr_fixed_t near;    ///< The distance to the near plane, more than 0 for a perspective projection.
    sr_fixed_t far;     ///< The distance to the far plane, more than near.
    uint32_t scope;     ///< It draws the nodes whose scope shares a bit with this. 0 for all.
    uint8_t type;       ///< SR_3D_PROJECTION_PERSPECTIVE (0) or SR_3D_PROJECTION_ORTHOGRAPHIC.
    uint8_t reserved[3];///< 0.
} sr_3d_node_camera_t;

/** sr_3d_node_light_t::type: an ambient light, which reaches everything from every side. */
#define SR_3D_NODE_LIGHT_AMBIENT 0

/** sr_3d_node_light_t::type: a directional light, which shines down its node's -z axis. */
#define SR_3D_NODE_LIGHT_DIRECTIONAL 1

/** sr_3d_node_light_t::type: an omni light, which shines every way from its node's position. */
#define SR_3D_NODE_LIGHT_OMNI 2

/** sr_3d_node_light_t::type: a spot light, which shines a cone down its node's -z axis. */
#define SR_3D_NODE_LIGHT_SPOT 3

/**
 *  A light that a node holds and places, as sr_3d_light_t has it, or an ambient light.
 *  sr_3d_world_draw() says which lights each mesh is lit with. Its layout is the asset packs' format,
 *  as sr_3d_node_t's is.
 */
typedef struct
{
    sr_3d_color_t color;            ///< Its colour, with its intensity multiplied in.
    sr_fixed_t attenuation[3];      ///< Omni and spot: the constant, linear and quadratic attenuation, as M3G's.
    sr_fixed_t spot_angle;          ///< Spot: half its cone's angle in degrees.
    sr_fixed_t spot_exponent;       ///< Spot: how fast it falls off towards the cone's edge.
    uint32_t scope;                 ///< It lights the nodes whose scope shares a bit with this. 0 for all.
    uint8_t type;                   ///< SR_3D_NODE_LIGHT_AMBIENT (0) to SR_3D_NODE_LIGHT_SPOT.
    uint8_t reserved[3];            ///< 0.
} sr_3d_node_light_t;

/**
 *  Particles that a node holds: their emitter, which the node places, and how many there can be.
 *  @code
 *  // A fire, and an explosion that is over in a second.
 *  { .emitter = { .sprite = &flame, .rate = SR_INT32_TO_FIXED(40), .lifetime = SR_FIXED_1, .velocity = { 0, SR_FIXED_1, 0 } } }
 *  { .emitter = { .sprite = &spark, .lifetime = SR_FIXED_1, .velocity_variation = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }, .burst = 40 }
 *  @endcode
 *  sr_3d_world_advance() says when particles are born, and sr_3d_world_draw() how they are drawn.
 */
typedef struct
{
    sr_3d_particles_emitter_t emitter;  ///< How particles are born and change, in the node's space. Each world node has a copy of it, but not of its sprite.
    uint16_t capacity;                  ///< The most particles that can be alive at once. Those that would be born beyond it are left out. 0 for enough for the emitter's rate and one burst: give one where the rate is raised later, or where the game adds bursts of its own.
    uint16_t burst;                     ///< How many particles are born at once when the node starts, whatever the emitter's rate, or 0 for none.
} sr_3d_node_particles_t;

/** @} */

/**
 *  @defgroup sr_3d_scene_animation Node animation
 *  Animating a prefab's nodes, their materials, lights and cameras, and playing the clips on each
 *  instance. Clips, animators and skins are sr_3d.h's.
 *  @{
 */

/** sr_3d_node_channel_t::property: a node's position. 3 values, each an sr_fixed_t. */
#define SR_3D_NODE_CHANNEL_TRANSLATION 0

/** sr_3d_node_channel_t::property: a node's rotation. 4 values, an sr_3d_quaternion_t's. */
#define SR_3D_NODE_CHANNEL_ROTATION 1

/** sr_3d_node_channel_t::property: a node's scale. 3 values, each an sr_fixed_t and none 0. */
#define SR_3D_NODE_CHANNEL_SCALE 2

/** sr_3d_node_channel_t::property: whether a node is visible. 1 value, 0 to hide it, held between key frames rather than blended. */
#define SR_3D_NODE_CHANNEL_VISIBLE 3

/** sr_3d_node_channel_t::property: a node's fade. 1 value from 0 to 255, blended. */
#define SR_3D_NODE_CHANNEL_FADE 4

/** sr_3d_node_channel_t::property: a sprite's frame. 1 value, held between key frames rather than blended. */
#define SR_3D_NODE_CHANNEL_FRAME 5

/** sr_3d_node_channel_t::property: whether a node can be picked. 1 value, 0 to exclude it and its subtree from picking, held between key frames rather than blended. */
#define SR_3D_NODE_CHANNEL_PICKABLE 6

/** sr_3d_node_channel_t::property: a material's emissive colour. 3 values, an sr_3d_color_t's, blended. */
#define SR_3D_NODE_CHANNEL_EMISSIVE 7

/** sr_3d_node_channel_t::property: a material's diffuse colour. 3 values, an sr_3d_color_t's, blended. */
#define SR_3D_NODE_CHANNEL_DIFFUSE 8

/** sr_3d_node_channel_t::property: a material's specular colour. 3 values, an sr_3d_color_t's, blended. */
#define SR_3D_NODE_CHANNEL_SPECULAR 9

/** sr_3d_node_channel_t::property: a material's shininess. 1 value, an sr_fixed_t, blended. */
#define SR_3D_NODE_CHANNEL_SHININESS 10

/** sr_3d_node_channel_t::property: a material's transparency. 1 value from 0 to SR_FIXED_1, blended. */
#define SR_3D_NODE_CHANNEL_TRANSPARENCY 11

/** sr_3d_node_channel_t::property: a material's texture scale. 2 values, for u and v, each an sr_fixed_t and none 0, blended. */
#define SR_3D_NODE_CHANNEL_TEXCOORD_SCALE 12

/** sr_3d_node_channel_t::property: a material's texture offset. 2 values, for u and v, each an sr_fixed_t, blended. */
#define SR_3D_NODE_CHANNEL_TEXCOORD_OFFSET 13

/** sr_3d_node_channel_t::property: a light's colour, with its intensity multiplied in. 3 values, an sr_3d_color_t's, blended. */
#define SR_3D_NODE_CHANNEL_LIGHT_COLOR 14

/** sr_3d_node_channel_t::property: a camera's field of view, or an orthographic one's height, as sr_3d_node_camera_t::fovy. 1 value, blended. */
#define SR_3D_NODE_CHANNEL_CAMERA_FOVY 15

/** sr_3d_node_channel_t::property: the distances to a camera's near and far planes, as sr_3d_node_camera_t::near and far. 2 values, near first, blended. Far is kept at least 1/64 beyond near. */
#define SR_3D_NODE_CHANNEL_CAMERA_PLANES 16

/** sr_3d_node_channel_t::property: how many particles are born a second, as sr_3d_particles_emitter_t::rate. 1 value, blended. */
#define SR_3D_NODE_CHANNEL_PARTICLES_RATE 17

/** sr_3d_node_channel_t::property: the velocity that particles are born with, as sr_3d_particles_emitter_t::velocity. 3 values, blended. */
#define SR_3D_NODE_CHANNEL_PARTICLES_VELOCITY 18

/** sr_3d_node_channel_t::property: particles' scales, as sr_3d_particles_emitter_t::scale_birth and scale_death. 2 values, scale_birth first, blended. */
#define SR_3D_NODE_CHANNEL_PARTICLES_SCALES 19

/**
 *  sr_3d_node_channel_t::property: a flag to combine with any of the properties above. The channel
 *  then holds each key frame's values until the next key frame, rather than blending them, which is
 *  glTF's and M3G's step interpolation. It changes nothing for the properties that are always held:
 *  SR_3D_NODE_CHANNEL_VISIBLE, SR_3D_NODE_CHANNEL_FRAME and SR_3D_NODE_CHANNEL_PICKABLE.
 */
#define SR_3D_NODE_CHANNEL_STEPPED 0x80

/**
 *  What one channel of an animation changes: a property of a node, of one of its mesh's materials
 *  (SR_3D_NODE_CHANNEL_EMISSIVE to SR_3D_NODE_CHANNEL_TEXCOORD_OFFSET), or of the light, the
 *  camera or the emitter that it holds (SR_3D_NODE_CHANNEL_LIGHT_COLOR to
 *  SR_3D_NODE_CHANNEL_PARTICLES_SCALES). Every particle node has an emitter of its own. An instance's
 *  node has a copy of its own of each material, light and camera that a channel changes,
 *  so neither the prefab nor other instances change with it (sr_3d_world_node_unshare_material(),
 *  sr_3d_world_node_unshare_light(), sr_3d_world_node_unshare_camera()).
 *
 *  Values are blended from one key frame to the next, so a texture that scrolls round for ever
 *  needs a last key frame at a whole turn just before the clip loops. A channel whose values jump,
 *  such as a texture's offset that flips through pictures, takes SR_3D_NODE_CHANNEL_STEPPED and one
 *  key frame for each value. One that both blends and jumps needs two key frames close together for
 *  each jump.
 *  @code
 *  { SIGN, SR_3D_NODE_CHANNEL_TEXCOORD_OFFSET | SR_3D_NODE_CHANNEL_STEPPED, 0 }
 *  @endcode
 *  A material whose transparency rises above 0 is drawn with what blends, but still writes depth
 *  unless it has SR_3D_DEPTH_WRITE_OFF, as no channel changes that.
 */
typedef struct
{
    uint16_t node;      ///< The node, by its index in the prefab, not 0: the instance's group is the game's to place.
    uint8_t property;   ///< What changes: SR_3D_NODE_CHANNEL_TRANSLATION (0) to SR_3D_NODE_CHANNEL_PARTICLES_SCALES, with SR_3D_NODE_CHANNEL_STEPPED or not.
    uint8_t submesh;    ///< The submesh whose material changes, by its index in the node's mesh. It must have a material. 0 for a property of the node itself, a light, a camera or an emitter.
} sr_3d_node_channel_t;

/**
 *  An animation of a prefab's nodes. Its channels share key frames, and its clips select runs of
 *  those frames, as a mesh's clips select frames of its skin. Each key frame stores the values for
 *  every channel, one after another. An animation can change many nodes; the node it is played on
 *  determines where its clips start, not which nodes they change. No two animations of a prefab
 *  should change the same property of a node, or of the same submesh's material.
 *
 *  Several animations can be played on the same node. They share one animator, so that playing a
 *  clip, pausing or seeking applies to them all, and each has its own key frames. Nodes that need
 *  many key frames can then be in one animation and nodes that need few in another. These
 *  animations must have the same number of clips. The first of them in the prefab sets how long
 *  each clip lasts, whether it loops and its events; give the others' clips the same length.
 *
 *  An animation with no channels or clips can use the clips of the mesh whose skin it poses
 *  (SR_3D_NODE_SKIN_POSED_BY_ANIMATION). A character then needs only this animation node. If the
 *  animation poses several skins, the first skin in prefab order supplies the clips.
 *  @code
 *  channels:  node 3 translation | node 3 rotation | node 5 fade
 *  frame 0:   x y z              | x y z w         | a              values_count = 8
 *  frame 1:   x y z              | x y z w         | a
 *  @endcode
 */
typedef struct
{
    const sr_3d_node_channel_t* channels;   ///< What the values change, or NULL with no channels.
    const int32_t* frames;                  ///< The key frames: frames_count * values_count values.
    const sr_3d_animation_clip_t* clips;    ///< The animation's clips, or NULL with no channels to use those of the mesh whose skin it poses. A new instance starts the first clip at its beginning, so make it the resting pose, such as a closed door.
    uint16_t channels_count;                ///< How many channels there are, or 0 for an animation that only poses skins.
    uint16_t values_count;                  ///< How many values a key frame has: the sum of its channels'.
    uint16_t frames_count;                  ///< How many key frames there are, or 0 with no clips of its own.
    uint16_t clips_count;                   ///< How many clips there are. With no channels, 0 uses the clips of the mesh whose skin it poses; with channels, 0 means no clips play.
    uint16_t node;                          ///< The node this animation is played on; 0 means the instance's group. Animations played on the same node share its animator and must have the same number of clips.
} sr_3d_prefab_animation_t;

/** @} */

/**
 *  @addtogroup sr_3d_scene_prefabs
 *  @{
 */

/**
 *  A template: nodes and their animations, to make instances of. An instance is a copy of the
 *  nodes, which the game then changes freely. Nothing done to it reaches the prefab or another
 *  instance. A prefab is read-only: a const struct in a header, or one a pack holds. It must stay
 *  valid while any world has nodes of it.
 *
 *  Node 0 is the group that holds the instance; leave it all 0 so the game can place it. Where an
 *  index of 0 is allowed, it means either the group or no node. Each node refers to its object by
 *  an index into the relevant prefab table, and multiple nodes can refer to the same object:
 *  @code
 *  enum { MESH_CRATE, MESH_LID, MESHES_COUNT };
 *  static const sr_3d_mesh_t* const meshes[MESHES_COUNT] = { &crate_mesh, &lid_mesh };
 *  enum { CRATE_GROUP, CRATE_BOX, CRATE_LID, CRATE_COUNT };
 *  static const sr_3d_node_t nodes[CRATE_COUNT] =
 *  {
 *      [CRATE_BOX] = { .object = MESH_CRATE, .kind = SR_3D_NODE_KIND_MESH },
 *      [CRATE_LID] = { .placement.position[1] = SR_FIXED_1, .object = MESH_LID, .parent = CRATE_BOX, .kind = SR_3D_NODE_KIND_MESH },
 *  };
 *  static const sr_3d_prefab_t crate = { .nodes = nodes, .meshes = meshes, .nodes_count = CRATE_COUNT, .meshes_count = MESHES_COUNT };
 *  @endcode
 */
typedef struct
{
    const sr_3d_node_t* nodes;                  ///< The nodes, parents before their children. The first is left all 0, for the instance's group.
    const sr_3d_mesh_t* const* meshes;          ///< The meshes that nodes hold, or NULL for none.
    const sr_3d_sprite_t* const* sprites;       ///< The sprites that nodes hold, or NULL for none.
    const sr_3d_node_camera_t* cameras;         ///< The cameras that nodes hold, or NULL for none.
    const sr_3d_node_light_t* lights;           ///< The lights that nodes hold, or NULL for none.
    const sr_3d_prefab_animation_t* animations; ///< The animations, or NULL for none.
    const sr_3d_node_particles_t* particles;    ///< The particles that nodes hold, or NULL for none.
    uint16_t nodes_count;                       ///< How many nodes there are, the first included. 0 for an empty prefab.
    uint16_t meshes_count;                      ///< How many meshes there are.
    uint16_t sprites_count;                     ///< How many sprites there are.
    uint16_t cameras_count;                     ///< How many cameras there are.
    uint16_t lights_count;                      ///< How many lights there are.
    uint16_t animations_count;                  ///< How many animations there are.
    uint16_t particles_count;                   ///< How many particles' descriptions there are.
} sr_3d_prefab_t;

/** sr_3d_scene_t::clear: clears nothing. The caller clears. */
#define SR_3D_SCENE_CLEAR_NONE 0

/** sr_3d_scene_t::clear: clears the z-buffer alone, to draw over what is drawn. */
#define SR_3D_SCENE_CLEAR_Z_BUFFER 1

/** sr_3d_scene_t::clear: clears the z-buffer, and the pixels to background_color with background_image stretched over it if there is one. */
#define SR_3D_SCENE_CLEAR_COLOR 2

/** A prefab, the environment, with what it is drawn with. It is read-only, as a prefab is. */
typedef struct
{
    const sr_3d_prefab_t* environment;          ///< The environment, or NULL for an empty one.
    const sr_backbuffer_t* background_image;    ///< Drawn behind everything, or NULL for none.
    const sr_3d_fog_t* fog;                     ///< Every mesh's and sprite's fog, or NULL for none.
    uint16_t camera;                            ///< The environment's camera node, by its index, or 0 for none.
    uint8_t clear;                              ///< What a frame clears first: SR_3D_SCENE_CLEAR_NONE (0) to SR_3D_SCENE_CLEAR_COLOR.
    uint8_t background_color[3];                ///< The background's red, green and blue, each 0 to 255.
} sr_3d_scene_t;

/** @} */

/**
 *  @defgroup sr_3d_scene_worlds Worlds and nodes
 *  The live nodes of a game: making a world, adding instances of prefabs to it, and finding,
 *  moving, reparenting and removing their nodes.
 *  @{
 */

/**
 *  Names a node of a world. It is that world's alone. Once its node is removed it names none: the
 *  next node in its place has another handle, until that place has been used 65535 times.
 */
typedef uint32_t sr_3d_world_node_handle_t;

/** A handle that names no node. It is 0, so a zeroed handle is none. */
#define SR_3D_WORLD_NODE_NONE 0

/** sr_3d_world_node_t::bone of a node that hangs from its parent, not from a bone. */
#define SR_3D_WORLD_NODE_NO_BONE 0xff

/** What plays one animation of an instance. Internal: sr_3d_world_node_animator() gives its animator. */
typedef struct sr_3d_world_animator_t
{
    sr_3d_animator_t animator;                  ///< Its clips are the animation's, or those of the mesh whose skin it poses. Of one that follows, only its clips and the key frames that its blend holds are used.
    const sr_3d_prefab_animation_t* animation;  ///< What it plays, or NULL for one that is free.
    struct sr_3d_world_animator_t* next;        ///< What plays the next animation on the same node, or NULL.
    uint16_t group;                             ///< The index of the instance's group, which its prefab's nodes come after, or 0xffff for one that follows: it plays at the time of the node's first, whose group is its own.
    uint16_t first_posed_skin;                  ///< The index of the first node whose skin the node's animations pose, or 0xffff. One that follows has none.
} sr_3d_world_animator_t;

/**
 *  A world node, returned by sr_3d_world_node(). The caller may change its fields, except for
 *  fields animated by a clip (which sr_3d_world_advance() overwrites), fields marked read-only and
 *  internal fields. The fields are ordered as a draw reads them, since a world is often larger
 *  than the cache. run is near the placement because sr_3d_world_advance() reads the two together
 *  for every animated node.
 */
typedef struct
{
    sr_3d_pose_t pose;                      ///< The pose of a mesh with a skin. The library's if an animation poses the skin.
    uint32_t id;                            ///< What it is found by, or 0 for none.
    uint16_t run;                           ///< Internal: the first index of the run it was made in, 0xffff once it is removed, or in a free run's first place the next free run's.
    uint16_t generation;                    ///< Internal: the half of its handle that tells it from the nodes before and after it in its place. Never 0.
    uint32_t scope;                         ///< Which cameras draw it, lights light it and picks reach it: those whose scope shares a bit with it. 0 for none.
    const void* object;                     ///< To read: what it holds, by its kind, or NULL for a group. A light's or a camera's is the node's own copy once it has one (sr_3d_world_node_unshare_light(), sr_3d_world_node_unshare_camera()), as one that an animation changes does from the start. A particle node's is its particle system (sr_3d_world_node_particles()).
    sr_3d_placement_t placement;            ///< Where it is in its parent's space. One on a bone is placed in its parent's mesh's space, against the mesh at rest.
    uint8_t fade;                           ///< How far it is faded out, from 0 for opaque to 255 for invisible. Its ancestors fade it too: what each leaves of it is multiplied.
    bool visible;                           ///< False hides it and its subtree. They can still be picked, so each draw still works out where they are: clear pickable too to save that (sr_3d_world_draw()).
    bool pickable;                          ///< False excludes this node and its subtree from picking, regardless of visibility.
    uint8_t kind;                           ///< To read: what it holds, SR_3D_NODE_KIND_GROUP (0) to SR_3D_NODE_KIND_PARTICLES.
    uint8_t bone;                           ///< To read: the bone of its parent's skin that it hangs from, or SR_3D_WORLD_NODE_NO_BONE.
    uint8_t drawn_alpha;                    ///< Internal: while the world is drawn, how opaque its fade and its ancestors' leave it, to 255. 0 for a hidden one, and between draws.
    bool placed;                            ///< Internal: whether the last draw set its world transform. Out of date under a node that it didn't.
    bool moved;                             ///< Internal: whether the last draw made its world transform anew, as it then does those under it.
    sr_3d_world_node_handle_t parent;       ///< To read: its parent, or SR_3D_WORLD_NODE_NONE for the world's root alone.
    sr_3d_world_node_handle_t first_child;  ///< To read: its first child, or SR_3D_WORLD_NODE_NONE.
    sr_3d_world_node_handle_t next_sibling; ///< To read: its parent's next child, or SR_3D_WORLD_NODE_NONE.
    sr_3d_placement_t placed_from;          ///< Internal: the placement that its world transform was made from, so that one that stays is kept. With a scale of 0 it is to be made anew.
    sr_3d_transform_t world;                ///< To read: its transform to world space, as the last draw made it. One in a subtree both hidden and not pickable keeps an older one. sr_3d_world_node_transform() gives it as it is now.
    sr_fixed_t drawn_depth;                 ///< Internal: while the world is drawn, where its origin is along the camera's +z axis: less is further away.
    uint16_t next_drawn;                    ///< Internal: while the world is drawn, the index of the node to draw after it, or 0xffff. A light, which isn't drawn, keeps the next light's here.
    uint8_t drawn_rank;                     ///< Internal: while the world is drawn, the layer and kind of what is drawn of it next.
    bool drawn_unsorted;                    ///< Internal: while the world is drawn, whether what is drawn of it next goes by its index if it is opaque, before what goes by its depth.
    sr_3d_world_animator_t* animator;       ///< Internal: what plays the first animation on it, or NULL.
    uint16_t frame;                         ///< A sprite's frame of its sheet.
    uint16_t first_copy;                    ///< Internal: the index of the first of its own copies, of its mesh's materials or of its light or camera, or 0xffff for none.
    uint16_t run_count;                     ///< Internal: in a run's first place, how many nodes the run has.
    uint16_t run_live;                      ///< Internal: in a run's first place, how many of its nodes aren't removed. 0 for a free run.
    uint16_t next_posed_skin;               ///< Internal: the index of the next node whose skin the same animator poses, or 0xffff. It outlives the node, as its place does.
    uint16_t held_frame;                    ///< Internal: for a skin that an animator poses, the key frame that its blend holds.
} sr_3d_world_node_t;

/** Items in blocks that never move, found through a table of pointers to them. Internal. */
typedef struct
{
    void** chunks;              ///< The table: each block's address.
    uint32_t chunks_count;      ///< How many blocks there are.
    uint32_t chunks_capacity;   ///< How many the table has room for.
    uint32_t chunk_size;        ///< How many bytes a block has.
} sr_3d_world_pool_t;

/**
 *  The nodes of a scene as a game changes them: see sr_3d_world_create(). The fields from camera
 *  to clear are the caller's to change, and are set from the scene to begin with. The others are
 *  to read, or the library's.
 */
typedef struct
{
    sr_3d_world_node_handle_t camera;           ///< The camera node that it is drawn through, or SR_3D_WORLD_NODE_NONE.
    const sr_3d_fog_t* fog;                     ///< Every mesh's and sprite's fog, or NULL for none.
    const sr_backbuffer_t* background_image;    ///< Drawn behind everything, or NULL for none.
    uint8_t background_color[3];                ///< The background's red, green and blue, each 0 to 255.
    uint8_t clear;                              ///< What a frame clears first: SR_3D_SCENE_CLEAR_NONE (0) to SR_3D_SCENE_CLEAR_COLOR.
    sr_3d_world_node_handle_t root;             ///< To read: the node that every other is under, a group: the environment's instance.
    sr_3d_camera_t drawn_camera;                ///< To read: the camera that the last draw drew through.
    uint32_t drawn_scope;                       ///< Internal: the scope of the last draw's camera. 0 before the first draw.
    sr_allocator_t allocator;                   ///< Internal: where its memory comes from.
    sr_3d_world_pool_t nodes;                   ///< Internal: its nodes.
    sr_3d_world_pool_t animators;               ///< Internal: its nodes' animators.
    sr_3d_world_pool_t copies;                  ///< Internal: its nodes' own copies of materials, lights and cameras.
    sr_3d_world_pool_t particles;               ///< Internal: its nodes' particle systems, and those kept for new nodes.
    uint32_t particles_started;                 ///< Internal: how many particle nodes it has had, which gives each random numbers of its own.
    uint16_t free_run;                          ///< Internal: the first index of the first free run of nodes, or 0xffff.
    uint16_t first_light;                       ///< Internal: the lowest index of a light, or 0xffff.
} sr_3d_world_t;

/**
 *  Makes a world, with the scene's camera, fog, background and clear. Its root is an instance of
 *  the scene's environment, as sr_3d_world_instantiate() makes one.
 *  @param scene        the scene, whose environment, fog and background image must stay valid
 *                      while the world uses them. NULL, or a scene with no environment, gives a
 *                      root with nothing under it. NULL also gives no camera, fog or background,
 *                      with nothing cleared.
 *  @param allocator    the allocator for the world: a small block for itself, then blocks of
 *                      SR_3D_WORLD_CHUNK_NODES nodes and smaller ones of animators and of
 *                      nodes' own materials, lights and cameras, with a table of each, as it
 *                      needs them, and a block for each particle system. It keeps them all until it is destroyed.
 *  @return the world, or NULL if an allocation fails, which leaves nothing allocated.
 */
sr_3d_world_t* sr_3d_world_create(const sr_3d_scene_t* scene, sr_allocator_t allocator);

/**
 *  Destroys a world and frees its memory. Its handles and the pointers to its nodes, animators and
 *  nodes' own materials, lights and cameras can't be used after it.
 *  @param world    the world, or NULL to do nothing.
 */
void sr_3d_world_destroy(sr_3d_world_t* world);

/**
 *  Gives a handle's node. The pointer stays valid until the node is removed or the world is
 *  destroyed: nodes never move, however many are added.
 *  @param world    the world.
 *  @param node     the node's handle, one of this world's.
 *  @return the node, or NULL if it was removed or the handle is SR_3D_WORLD_NODE_NONE.
 */
sr_3d_world_node_t* sr_3d_world_node(const sr_3d_world_t* world, sr_3d_world_node_handle_t node);

/**
 *  Makes an instance of a prefab: a group at the identity, with the prefab's roots as its children
 *  in the prefab's order. The group places, hides, fades or removes the whole instance.
 *  @code
 *  prefab:  0 body            world:  parent
 *             1 hand                    instance     the handle returned
 *           2 shadow                      body
 *                                           hand
 *                                         shadow
 *  @endcode
 *  Each node that animations with clips, their own or a mesh's, are played on gets an animator, as
 *  does the group. The animator plays their first clip from the start. The nodes begin as that
 *  clip's first frame has them. Each material, light and camera that those animations change is
 *  copied for its node (sr_3d_world_node_unshare_material()).
 *  Each particle node gets a particle system, with no particles until sr_3d_world_advance().
 *  It allocates only when the world has no run of free nodes long enough for the prefab's and one
 *  more, or too few free animators, copies or particle systems with room enough.
 *  @param world    the world.
 *  @param prefab   the prefab, which must stay valid while the world has nodes of it.
 *  @param parent   the node to put the instance under, as its first child.
 *  @return the group's handle, or SR_3D_WORLD_NODE_NONE with the world as it was if an allocation
 *          fails or the world would have more than about 65500 nodes or copies.
 */
sr_3d_world_node_handle_t sr_3d_world_instantiate(sr_3d_world_t* world, const sr_3d_prefab_t* prefab, sr_3d_world_node_handle_t parent);

/**
 *  Adds a node of no prefab: at the identity, visible, pickable, opaque, in every scope and with no
 *  id. Change it through sr_3d_world_node(). It allocates only when the world has no free node, or
 *  for particles no free system with room enough.
 *  @param world    the world.
 *  @param kind     what it holds: SR_3D_NODE_KIND_GROUP (0) to SR_3D_NODE_KIND_PARTICLES.
 *  @param object   what it holds, as its kind says, which must stay valid while the node is there.
 *                  NULL for a group. For particles it is a const sr_3d_node_particles_t*, which is
 *                  copied: only its sprite must stay valid.
 *  @param parent   the node to put it under, as its first child.
 *  @return its handle, or SR_3D_WORLD_NODE_NONE with the world as it was if an allocation fails
 *          or the world is full.
 */
sr_3d_world_node_handle_t sr_3d_world_node_add(sr_3d_world_t* world, uint32_t kind, const void* object, sr_3d_world_node_handle_t parent);

/**
 *  Removes a node and its subtree, with any other instances in it. Their handles name nothing from
 *  then on. Reparent what should stay first. It frees no memory: the world keeps it for other
 *  nodes. An instance's nodes are used again once all of them are removed, any reparented out of
 *  it included. A particle node's particles vanish with it. To let them live out their lives, take
 *  the node out first, stop it, and remove it once it is empty:
 *  @code
 *  sr_3d_world_node_reparent(world, trail, world->root, .in_place = true);
 *  sr_3d_world_node_particles(world, trail)->emitter.rate = 0;
 *  sr_3d_world_node_remove(world, rocket);
 *  // Each frame:
 *  if (sr_3d_world_node_particles(world, trail)->count == 0) { sr_3d_world_node_remove(world, trail); }
 *  @endcode
 *  @param world    the world.
 *  @param node     the node, which can't be the world's root.
 */
void sr_3d_world_node_remove(sr_3d_world_t* world, sr_3d_world_node_handle_t node);

/**
 *  sr_3d_world_node_reparent()'s last argument and the optional one after it, given by name. One
 *  left out is zero, which means its default.
 */
typedef struct
{
    sr_3d_world_node_handle_t parent;   ///< The node's new parent, which can't be the node or in its subtree: sr_3d_world_node_reparent()'s last positional argument.
    bool in_place;                      ///< True to keep the node where it is in the world. False, the default, to keep its placement.
} sr_3d_world_node_reparent_args_t;

/**
 *  Puts a node and its subtree under another parent, as its first child. It remains part of the
 *  instance it was made in, for sr_3d_world_instance_node() and sr_3d_world_node_find(). It takes
 *  its new parent's visibility, fade and bone pose, and no longer inherits those from its old
 *  parent. Any clip animating the node continues in the new parent's space.
 *  - **By default** the node keeps its placement, which is then in the new parent's space, so it
 *    moves in the world: a sword at the identity goes into the hand it is put under.
 *  - **In place** it stays where it is in the world, as the placements and poses are now, and its
 *    placement changes to suit: a sword is dropped where the hand had it. A clip that animates its
 *    placement writes over that at the next sr_3d_world_advance().
 *  - **Limits of a placement**: turning a node under a parent with non-uniform scale can shear its
 *    transform. In-place reparenting preserves its position, except for rounding, but its rotation
 *    and scale are approximate. If the parent's scale has rounded to zero, the node keeps its
 *    placement.
 *
 *  It allocates nothing.
 *  @param world    the world.
 *  @param node     the node, which can't be the world's root.
 *  @param args     the new parent and the optional argument (sr_3d_world_node_reparent_args_t).
 */
void sr_3d_world_node_reparent_with_args(sr_3d_world_t* world, sr_3d_world_node_handle_t node, sr_3d_world_node_reparent_args_t args);

/**
 *  Puts a node under another parent: sr_3d_world_node_reparent_with_args() with the parent last,
 *  then any optional argument by name (sr_3d_world_node_reparent_args_t).
 *  @code
 *  sr_3d_world_node_reparent(world, sword, hand);                          // into the hand
 *  sr_3d_world_node_reparent(world, sword, world->root, .in_place = true); // dropped where it is
 *  @endcode
 */
#define sr_3d_world_node_reparent(world, node, ...) \
    sr_3d_world_node_reparent_with_args(world, node, SR_ARGS(sr_3d_world_node_reparent_args_t){ .parent = __VA_ARGS__ })

/**
 *  sr_3d_world_node_reparent_to_bone()'s last argument and the optional one after it, given by
 *  name. One left out is zero, which means its default.
 */
typedef struct
{
    uint32_t bone;  ///< The bone of the new parent's skin to hang the node from: sr_3d_world_node_reparent_to_bone()'s last positional argument.
    bool in_place;  ///< True to keep the node where it is in the world. False, the default, to keep its placement.
} sr_3d_world_node_reparent_to_bone_args_t;

/**
 *  Puts a node and its subtree on a bone of another parent's skin, to move with it. It is otherwise
 *  sr_3d_world_node_reparent_with_args(). Its placement is then in the parent's mesh's space,
 *  against the mesh at rest.
 *  @param world    the world.
 *  @param node     the node, which can't be the world's root.
 *  @param parent   its new parent, a mesh with a skin, which can't be the node or in its subtree.
 *  @param args     the bone and the optional argument (sr_3d_world_node_reparent_to_bone_args_t).
 */
void sr_3d_world_node_reparent_to_bone_with_args(sr_3d_world_t* world, sr_3d_world_node_handle_t node, sr_3d_world_node_handle_t parent, sr_3d_world_node_reparent_to_bone_args_t args);

/**
 *  Puts a node on a bone: sr_3d_world_node_reparent_to_bone_with_args() with the bone last, then any
 *  optional argument by name (sr_3d_world_node_reparent_to_bone_args_t).
 *  @code
 *  sr_3d_world_node_reparent_to_bone(world, hat, body, GOBLIN_BONE_HEAD);
 *  sr_3d_world_node_reparent_to_bone(world, arrow, body, GOBLIN_BONE_TORSO, .in_place = true); // sticks where it hit
 *  @endcode
 */
#define sr_3d_world_node_reparent_to_bone(world, node, parent, ...) \
    sr_3d_world_node_reparent_to_bone_with_args(world, node, parent, SR_ARGS(sr_3d_world_node_reparent_to_bone_args_t){ .bone = __VA_ARGS__ })

/**
 *  Finds a prefab's node by its id. Its index is the same in every instance:
 *  sr_3d_world_instance_node() gives an instance's node from it with no search.
 *  @param prefab   the prefab.
 *  @param id       the id.
 *  @return the index of the first node with the id, or 0 if there is none or the id is 0.
 */
uint32_t sr_3d_prefab_node_find(const sr_3d_prefab_t* prefab, uint32_t id);

/**
 *  Gives an instance's own node for one of its prefab's, with no search. It does so wherever the
 *  node has been reparented to.
 *  @param world    the world.
 *  @param instance the instance, from sr_3d_world_instantiate(), or the world's root for the
 *                  environment's.
 *  @param index    the node's index in the instance's prefab, as sr_3d_prefab_node_find() gives it.
 *  @return the node's handle, or SR_3D_WORLD_NODE_NONE if it was removed or the index is
 *          0, which is no node's: the instance's group is the instance itself.
 */
sr_3d_world_node_handle_t sr_3d_world_instance_node(const sr_3d_world_t* world, sr_3d_world_node_handle_t instance, uint32_t index);

/**
 *  Finds an instance's node by its id, searching those made with it in its prefab's order. It
 *  doesn't find nodes put under the instance afterwards, such as another instance's: search that
 *  instance, or walk the subtree with sr_3d_world_node_next(). To find the same node of many
 *  instances use sr_3d_prefab_node_find() once.
 *  @param world    the world.
 *  @param instance the instance, from sr_3d_world_instantiate(), or the world's root for the
 *                  environment's.
 *  @param id       the id, as sr_3d_world_node_t::id has it now.
 *  @return the handle of the first node with the id that isn't removed, or SR_3D_WORLD_NODE_NONE
 *          if there is none or the id is 0.
 */
sr_3d_world_node_handle_t sr_3d_world_node_find(const sr_3d_world_t* world, sr_3d_world_node_handle_t instance, uint32_t id);

/**
 *  Gives the next node of a walk through a subtree, depth first, each node before its children:
 *  @code
 *  for (sr_3d_world_node_handle_t n = world->root; n != SR_3D_WORLD_NODE_NONE;)
 *  {
 *      const sr_3d_world_node_t* node = sr_3d_world_node(world, n);
 *      if (node->visible) { visit(node); }
 *      n = sr_3d_world_node_next(world, world->root, n, !node->visible); // Skips what it hides.
 *  }
 *  @endcode
 *  The walk keeps nothing but the node it is at. To remove or reparent that node, take the next one
 *  first with its children skipped.
 *  @param world            the world.
 *  @param within           the node whose subtree is walked, where the walk starts.
 *  @param node             the node the walk is at: within, or a node under it.
 *  @param skip_children    true to leave out the rest of node's subtree.
 *  @return the next node, or SR_3D_WORLD_NODE_NONE after the last.
 */
sr_3d_world_node_handle_t sr_3d_world_node_next(const sr_3d_world_t* world, sr_3d_world_node_handle_t within, sr_3d_world_node_handle_t node, bool skip_children);

/**
 *  Computes a node's transform in world space from the current placements and poses. Use it when
 *  the transform is needed before drawing, for example to position a camera that follows the node.
 *  It gives the same transform as a draw would; hidden nodes have transforms too.
 *  @code
 *  world = parent's world * placement            // in its parent's space
 *  world = parent's world * bone * placement     // on a bone, in the parent's pose
 *  @endcode
 *  It works through all the node's ancestors at each call. After a draw, sr_3d_world_node_t::world
 *  has the same for nothing until something moves.
 *  @param world            the world.
 *  @param node             the node.
 *  @param[out] transform   its transform from its own space to world space, set.
 */
void sr_3d_world_node_transform(const sr_3d_world_t* world, sr_3d_world_node_handle_t node, sr_3d_transform_t* transform);

/** @} */

/**
 *  @addtogroup sr_3d_scene_animation
 *  @{
 */

/**
 *  Advances every animator in the world (sr_3d_animator_advance()), then writes each clip's current
 *  values into the nodes it animates, then advances the particles. Call it once per frame, before the game makes its own changes
 *  to nodes.
 *  @code
 *  sr_3d_world_advance(world, seconds);
 *  const sr_3d_animator_t* animator = sr_3d_world_node_animator(world, door);
 *  if (animator->events & SR_3D_ANIMATOR_FINISHED)
 *  {
 *      sr_3d_world_node_play(world, door, DOOR_CLIP_IDLE, 0, SR_3D_PLAY_FROM_START);
 *  }
 *  @endcode
 *  - **What is written**: the properties that the animation has channels for, at every call, whether
 *    or not the animator is paused or has finished. A node's other properties are the caller's
 *    alone.
 *  - **Between key frames** positions, rotations, scales, fades and the properties of materials,
 *    lights and cameras are blended, unless their channel has SR_3D_NODE_CHANNEL_STEPPED. Such
 *    channels, visibility, whether a node can be picked and sprites' frames are held until the next
 *    key frame. While one clip blends into another, they keep the values that they had when the
 *    blend began, until it ends. If another clip is played before then, they keep them until that
 *    clip's blend ends.
 *  - **A skin that the animation poses** (sr_3d_node_t::animation) takes its mesh's clip of the
 *    same index at the animator's time, and blends from clip to clip as its animator does.
 *  - **Nodes that were removed** are left out. Reparented ones are still animated, in their new
 *    parent's space, for as long as the node that the animation is played on is there.
 *  - **Particles** (sr_3d_node_particles_t) move on as sr_3d_particles_advance() does, and are born at
 *    their node's place at the time of this call. If the game moves the node afterwards, the births
 *    follow in the next call. Particles stay where they are in the world when their node moves.
 *  - **A particle node starts** at its first call here while it is visible, with every ancestor
 *    visible, and has its burst (sr_3d_node_particles_t::burst) then. An instance can therefore be
 *    placed after it is made. Hiding the node, or an ancestor, removes its particles at the next
 *    call, and costs next to nothing from then on. Showing it starts it again, burst included, so
 *    an explosion can be hidden and shown again rather than made anew.
 *
 *  It allocates nothing.
 *  @param world    the world.
 *  @param seconds  the time since the last call, such as a frame's. 0 writes the nodes again, such
 *                  as after sr_3d_animator_seek().
 */
void sr_3d_world_advance(sr_3d_world_t* world, sr_fixed_t seconds);

/**
 *  Plays a clip on a node's animator, as sr_3d_animator_play() does, then immediately writes its
 *  values into the animated nodes. This lets a clip played after sr_3d_world_advance() appear in
 *  the same frame. Every animation played on the node changes to its clip of that index.
 *  @param world            the world.
 *  @param node             the node that the animation is played on: sr_3d_prefab_animation_t::node,
 *                          or the instance.
 *  @param clip             the clip, an index into the animation's, or the mesh's if it has none.
 *  @param blend_seconds    how long the blend into it takes, 0 or more: 0 changes at once.
 *  @param flags            SR_3D_PLAY_FROM_START, or SR_3D_PLAY_SYNCED, with SR_3D_PLAY_ONCE or
 *                          not.
 */
void sr_3d_world_node_play(sr_3d_world_t* world, sr_3d_world_node_handle_t node, uint32_t clip, sr_fixed_t blend_seconds, uint32_t flags);

/**
 *  Returns a node's animator so the caller can read its events, clip and time; change its speed or
 *  paused state; or call sr_3d_animator_passed(), sr_3d_animator_finished() or
 *  sr_3d_animator_seek(). Changes to the animator take effect at the next sr_3d_world_advance(),
 *  in every animation played on the node. Its clips are those of the first of them in the prefab.
 *  Use sr_3d_world_node_play(), not sr_3d_animator_play(), to play clips; calling the latter
 *  directly will leave the node's other animations, and any skins posed by this animator, out of
 *  sync with its blend. The pointer stays valid until the node is removed or the world is
 *  destroyed.
 *  @param world    the world.
 *  @param node     the node that the animation is played on: sr_3d_prefab_animation_t::node, or the
 *                  instance.
 *  @return the animator, or NULL if no animation is played on the node.
 */
sr_3d_animator_t* sr_3d_world_node_animator(const sr_3d_world_t* world, sr_3d_world_node_handle_t node);

/** @} */

/**
 *  @defgroup sr_3d_scene_copies Node materials and lights
 *  Giving one node its own copy of a material, light or camera, to change it for that node alone.
 *  @{
 */

/**
 *  Gives a mesh node its own copy of one of its mesh's materials, which it is drawn with from then
 *  on. Changing the copy changes that part of that node alone. A node that already has a copy, as
 *  one whose material is animated does, keeps it as it is.
 *  @code
 *  sr_3d_material_t* armour = sr_3d_world_node_unshare_material(world, enemy, ENEMY_ARMOUR);
 *  if (armour != NULL) { armour->diffuse = red; }
 *  @endcode
 *  - **What can change**: every field, at any time, the texture and layer included. The copy is
 *    read by sr_3d_world_draw(), which copies it in turn, so it can change as soon as a draw
 *    returns. A texture must stay as it is until the frame is presented.
 *  - **Animated properties** are written again by each sr_3d_world_advance(). The copy's other
 *    fields are the caller's.
 *  - **Picking** doesn't read the copy: it goes by the culling of the mesh's own material.
 *  - **How long it lasts**: until the node is removed. Assign the mesh's material to the copy to
 *    make the node look as it did.
 *
 *  It allocates only when the node has no copy yet and the world has none free. Drawing a node that
 *  has copies costs a little more than one that shares all of its materials.
 *  @param world    the world.
 *  @param node     the node, which must hold a mesh.
 *  @param submesh  the submesh, by its index in the mesh. It must have a material.
 *  @return the copy, which stays where it is until the node is removed or the world is destroyed.
 *          NULL, with the world as it was, if an allocation fails or the world has about 65500
 *          copies, lights' and cameras' included.
 */
sr_3d_material_t* sr_3d_world_node_unshare_material(sr_3d_world_t* world, sr_3d_world_node_handle_t node, uint32_t submesh);

/**
 *  Returns a mesh node's own copy of one of its mesh's materials, if it has one: one that
 *  sr_3d_world_node_unshare_material() made, or that an animation changes. It allocates nothing.
 *  NULL means the mesh's own material, as it does to sr_3d_hit_texcoords():
 *  @code
 *  const sr_3d_world_node_handle_t picked = sr_3d_world_pick(world, scope, x, y, &hit);
 *  sr_3d_hit_texcoords(mesh, &hit, sr_3d_world_node_material(world, picked, hit.submesh), uv);
 *  @endcode
 *  @param world    the world.
 *  @param node     the node, which must hold a mesh.
 *  @param submesh  the submesh, by its index in the mesh.
 *  @return the copy, or NULL if the node shares its mesh's.
 */
sr_3d_material_t* sr_3d_world_node_material(const sr_3d_world_t* world, sr_3d_world_node_handle_t node, uint32_t submesh);

/**
 *  Gives a light node its own copy of the light that it holds, which it shines with from then on.
 *  Changing the copy changes that node alone. A node that already has a copy, as one whose light is
 *  animated does, keeps it as it is.
 *  @code
 *  sr_3d_node_light_t* torch = sr_3d_world_node_unshare_light(world, node);
 *  if (torch != NULL) { torch->color = flicker; }
 *  @endcode
 *  - **What can change**: every field, at any time. sr_3d_world_draw() copies what it reads, so the
 *    light can change as soon as a draw returns.
 *  - **Animated properties** are written again by each sr_3d_world_advance(). The copy's other
 *    fields are the caller's.
 *  - **Where to read it**: sr_3d_world_node_t::object points to the copy, no longer to the light
 *    that the node was made with.
 *
 *  It allocates only when the node has no copy yet and the world has none free. A light with a copy
 *  costs a draw no more than one without.
 *  @param world    the world.
 *  @param node     the node, which must hold a light.
 *  @return the copy, which stays where it is until the node is removed or the world is destroyed.
 *          NULL, with the world as it was, if an allocation fails or the world has about 65500
 *          copies, materials' and cameras' included.
 */
sr_3d_node_light_t* sr_3d_world_node_unshare_light(sr_3d_world_t* world, sr_3d_world_node_handle_t node);

/**
 *  Gives a camera node its own copy of the camera that it holds, as
 *  sr_3d_world_node_unshare_light() does a light, such as to zoom:
 *  @code
 *  sr_3d_node_camera_t* camera = sr_3d_world_node_unshare_camera(world, world->camera);
 *  if (camera != NULL) { camera->fovy = SR_INT32_TO_FIXED(20); }
 *  @endcode
 *  Its values must stay in the ranges that sr_3d_node_camera_t gives.
 *  @param world    the world.
 *  @param node     the node, which must hold a camera.
 *  @return the copy, which stays where it is until the node is removed or the world is destroyed.
 *          NULL, with the world as it was, if an allocation fails or the world has about 65500
 *          copies, materials' and lights' included.
 */
sr_3d_node_camera_t* sr_3d_world_node_unshare_camera(sr_3d_world_t* world, sr_3d_world_node_handle_t node);

/** @} */

/**
 *  @defgroup sr_3d_scene_particles Node particles
 *  Changing the particles of one node, and adding to them.
 *  @{
 */

/**
 *  Returns a particle node's particle system, to change its emitter or read how many particles are
 *  alive. It is the node's alone.
 *  @code
 *  sr_3d_world_node_particles(world, fire)->emitter.rate = 0;    // it dies down
 *  @endcode
 *  The emitter's animated properties are written again by each sr_3d_world_advance(), which also sets
 *  the system's transform from the node. Don't advance the system, and add to it through
 *  sr_3d_world_node_burst().
 *  @param world    the world.
 *  @param node     the node, which must hold particles.
 *  @return the system, which stays valid until the node is removed or the world is destroyed.
 */
sr_3d_particles_t* sr_3d_world_node_particles(const sr_3d_world_t* world, sr_3d_world_node_handle_t node);

/**
 *  Adds particles to a particle node at once, as sr_3d_particles_burst() does, at the node's place at
 *  the time of the call. They are in the next draw. Those of a hidden node are removed at the next
 *  sr_3d_world_advance(). It allocates nothing.
 *  @param world    the world.
 *  @param node     the node, which must hold particles.
 *  @param count    how many particles to add. Those beyond the system's capacity
 *                  (sr_3d_node_particles_t::capacity) are left out.
 */
void sr_3d_world_node_burst(sr_3d_world_t* world, sr_3d_world_node_handle_t node, uint32_t count);

/** @} */

/**
 *  @defgroup sr_3d_scene_drawing Drawing a world
 *  Drawing a world as one of its cameras sees it, and drawing other things with its lights and
 *  nodes.
 *  @{
 */

/**
 *  sr_3d_world_draw()'s last argument and the optional ones after it, given by name. Those left out
 *  are zero, which means their defaults.
 */
typedef struct
{
    sr_3d_z_buffer_t* z_buffer;     ///< The z-buffer, the backbuffer's size, or NULL for none: sr_3d_world_draw()'s last positional argument.
    const sr_3d_camera_t* camera;   ///< A camera of the caller's own to draw through, which draws nodes of every scope but 0. NULL, the default, for the world's camera node.
    sr_run_parallel_t run;          ///< The threads to prepare and draw on: 0 for its display's (sr_display_t::run), or sr_run_serial for the calling thread alone.
} sr_3d_world_draw_args_t;

/**
 *  Draws a world: works out where its nodes are, clears as sr_3d_world_t::clear says, then draws
 *  its meshes, sprites and particles as sr_3d_draw_mesh() and sr_3d_draw_sprites() do, in its fog.
 *  - **What is drawn**: nodes that are visible, with every ancestor visible, whose scope shares a
 *    bit with the camera's. A node fades out by its fade and its ancestors'. At 255 it
 *    isn't drawn. A hidden camera can still be drawn through.
 *  - **What hiding saves**: a hidden node isn't drawn, but it can be picked (sr_3d_world_pick()),
 *    so each draw still works out its transform and its subtree's, and the bones that nodes hang
 *    from. Nodes are pickable to begin with, so a pool of hidden enemies costs this every frame.
 *    Clear sr_3d_world_node_t::pickable as well on the top node of what is out of use, and the draw
 *    skips its whole subtree:
 *  @code
 *  node->visible = false;      // not drawn, but placed at each draw
 *  node->pickable = false;     // nor placed, with its subtree: next to free
 *  @endcode
 *  - **Sprites' sizes**: a sprite with a size in world units (sr_3d_sprite_t::size) is scaled by
 *    its node and the node's ancestors: its width by the length of the node's x axis in the
 *    world, and its height by the y axis's. Turning the node doesn't turn the sprite, and a
 *    negative scale doesn't mirror it. A sprite drawn at its frame's pixel size keeps that size.
 *  - **Particles**: a node's particles are drawn together, from the oldest to the newest, at its
 *    place in the order below: their emitter's sprite gives their layer and whether they blend, and
 *    the node's origin their distance. A long trail can therefore be drawn in the wrong order with a
 *    window that it passes. The node's fade and scale apply to them as to a sprite, on top of their
 *    own. That costs a little more than a node at the scale 1 that isn't faded.
 *  - **The camera**: the viewport is the whole backbuffer. A camera node's scale, and its
 *    ancestors', doesn't change what it sees but for where it puts the camera.
 *  - **The lights**: each mesh is lit by the visible lights whose scope shares a bit with its own
 *    and with the camera's. The ambient lights are added up. The directional lights come next, then
 *    the omni and spot lights that reach the mesh's bounding box, up to SR_3D_MAX_LIGHTS in all. A
 *    mesh that no light reaches has only its materials' emissive colours.
 *  - **Too many lights**: the directional lights with the lowest indices are kept, and the omni and
 *    spot lights that are strongest at the mesh. Ties go to the lowest index, so that reparenting
 *    nodes changes nothing. An omni or spot light that is kept is dimmed as its strength comes
 *    within a quarter of the strongest one left out, down to black where they are equal, so that no
 *    light appears or disappears at once as things move. A mesh among more lights than it can have
 *    is therefore darker than they would make it. A light that is hidden or turns black gives up
 *    its place at once, so where a mesh has too many lights another can then appear. Split a large
 *    mesh, such as a floor, so that each part has the lights near it, or raise SR_3D_MAX_LIGHTS.
 *    Within each instance, lights' indices are in prefab order; the order among instances is
 *    unspecified.
 *  - **The order**: by layer, lowest first (sr_3d_material_t::layer, sr_3d_sprite_t::layer). In a
 *    layer what is opaque is drawn first, from front to back, as what is hidden costs less to draw
 *    after what hides it. What blends (sr_3d_material_blends()) follows, from back to front. A mesh
 *    whose materials differ in layer, or in whether they blend, is drawn in parts, each in its own
 *    place in the order: a car's body before a tree behind it, then its windows with the tree seen
 *    through them. Everything in a node that fades blends. Distance is along the camera's view to
 *    each node's origin, using one depth for the whole node. Large blended meshes that extend past
 *    each other can therefore be drawn in the wrong order. Ties follow prefab order within an
 *    instance; the order among instances and added nodes is unspecified.
 *  - **Opaque materials without depth**: where the z-buffer doesn't settle what shows, opaque
 *    objects aren't sorted by distance, but ordered as ties are. Without a z-buffer, this is so for
 *    all of them: a prefab whose nodes are listed from far to near is drawn that way. With one, it
 *    is so for those with a material or sprite that has SR_3D_DEPTH_TEST_OFF,
 *    SR_3D_DEPTH_WRITE_OFF or SR_3D_COLOR_WRITE_OFF, which are drawn before the rest of their
 *    layer. A sky is therefore behind everything else in its layer. An overlay needs a higher
 *    layer, as do instances and added nodes that must be drawn after others.
 *  - **The clear**: SR_3D_SCENE_CLEAR_COLOR starts a frame, with the background image stretched to
 *    the whole backbuffer as sr_3d_clear() does, whatever its size. SR_3D_SCENE_CLEAR_Z_BUFFER
 *    draws the world over what is drawn already, whatever its depth. SR_3D_SCENE_CLEAR_NONE draws
 *    it among what is drawn already, by depth.
 *  - **When**: into a display's backbuffer it is deferred as sr_3d_draw_mesh() is, so it can be
 *    called before sr_display_wait(). Nodes, and their own copies of materials, lights and cameras,
 *    can be changed and removed as soon as it returns. The meshes, sprites, meshes' materials,
 *    textures, fog and background image must stay as they are until the frame is presented.
 *
 *  It sets sr_3d_world_node_t::world and sr_3d_world_t::drawn_camera. Objects not held by the world
 *  can be drawn afterwards with that camera, sr_3d_world_t::fog and the lights that
 *  sr_3d_world_lighting() gives. The world itself allocates nothing.
 *  @param world        the world. Its camera is a camera node, unless args has a camera.
 *  @param backbuffer   the target: a pixmap, or a display's backbuffer.
 *  @param args         the z-buffer and the optional arguments (sr_3d_world_draw_args_t).
 */
void sr_3d_world_draw_with_args(sr_3d_world_t* world, sr_backbuffer_t* backbuffer, sr_3d_world_draw_args_t args);

/**
 *  Draws a world: sr_3d_world_draw_with_args() with the z-buffer last, then any optional arguments
 *  by name (sr_3d_world_draw_args_t). In C++, which needs C++20, they go in the order they are
 *  declared.
 *  @code
 *  sr_3d_world_draw(world, backbuffer, z_buffer);
 *  sr_3d_world_draw(world, backbuffer, z_buffer, .camera = &map_camera);
 *  @endcode
 *  A world over another, such as a weapon or a 3D HUD, each with a camera of its own:
 *  @code
 *  hud->clear = SR_3D_SCENE_CLEAR_Z_BUFFER;        // once, or in its scene
 *  sr_3d_world_draw(world, backbuffer, z_buffer);
 *  sr_3d_world_draw(hud, backbuffer, z_buffer);    // over all of the first
 *  sr_display_wait(display);                       // prepares both while the last frame is sent
 *  @endcode
 */
#define sr_3d_world_draw(world, backbuffer, ...) \
    sr_3d_world_draw_with_args(world, backbuffer, SR_ARGS(sr_3d_world_draw_args_t){ .z_buffer = __VA_ARGS__ })

/**
 *  Gives the lights that a world's last draw would have lit a mesh with, had it been in the world, to
 *  draw something that isn't:
 *  @code
 *  sr_3d_world_draw(world, backbuffer, z_buffer);
 *  sr_3d_lighting_t lighting;
 *  sr_3d_world_lighting(world, rocket.t, rocket_radius, SR_3D_NODE_SCOPE_ALL, &lighting);
 *  sr_3d_draw_mesh(backbuffer, z_buffer, &world->drawn_camera, &lighting, &rocket_mesh, NULL, &rocket);
 *  @endcode
 *  @param world            the world. Before its first draw it gives no lights.
 *  @param center           the centre in the world of a sphere around the mesh.
 *  @param radius           the sphere's radius, at least 0. The omni and spot lights that reach the
 *                          sphere are chosen from.
 *  @param scope            the mesh's scope: lights whose scope shares a bit with it light it.
 *                          SR_3D_NODE_SCOPE_ALL for every light.
 *  @param[out] lighting    receives the lights, all of it written.
 */
void sr_3d_world_lighting(const sr_3d_world_t* world, const sr_fixed_t center[3], sr_fixed_t radius, uint32_t scope, sr_3d_lighting_t* lighting);

/**
 *  Sets a sprite instance to what the world's last draw placed for a sprite node: its sprite, its
 *  frame, its position and its scale. Use it to draw or pick the sprite again in another way, as
 *  for an outline. The instance isn't faded, whatever the node's fade.
 *  @code
 *  sr_3d_sprite_instance_t instance;
 *  sr_3d_world_node_sprite_instance(world, node, &instance);
 *  sr_3d_draw_sprites(NULL, outline_z_buffer, &world->drawn_camera, &instance, 1);
 *  @endcode
 *  @param world            the world.
 *  @param node             the node, which must hold a sprite and have been placed by the last
 *                          draw: a node added since hasn't been, nor has one in a subtree both
 *                          hidden and not pickable.
 *  @param[out] instance    set to the sprite as it was placed.
 */
void sr_3d_world_node_sprite_instance(const sr_3d_world_t* world, sr_3d_world_node_handle_t node, sr_3d_sprite_instance_t* instance);

/** @} */

/**
 *  @defgroup sr_3d_scene_picking Picking in a world
 *  Finding the node at a point of a world's last draw, such as where a screen was touched.
 *  @{
 */

/**
 *  Picks a node: finds the nearest mesh or sprite at a point of the world's last draw, as
 *  sr_3d_pick_mesh() and sr_3d_pick_sprite() do.
 *  @code
 *  sr_3d_hit_t hit = { .t = SR_FIXED_MAX };
 *  const sr_3d_world_node_handle_t picked = sr_3d_world_pick(world, SCOPE_ENEMIES, SR_INT32_TO_FIXED(touch->x), SR_INT32_TO_FIXED(touch->y), &hit);
 *  if (picked != SR_3D_WORLD_NODE_NONE) { shoot(picked, hit.point); }
 *  @endcode
 *  - **What is picked**: nodes that are pickable, with every ancestor so too, whose scope shares a
 *    bit with the one given. What is behind any others is picked through them.
 *  - **Whether it is seen doesn't count**: a hidden node is picked, as is one faded out or that the
 *    camera's scope leaves out. So a detailed mesh can have a simple one to be picked by:
 *  @code
 *  group                     placed and moved
 *    detailed mesh           visible, not pickable
 *    box or quad             hidden, pickable
 *  @endcode
 *    To take a thing out of the game without removing it, clear both. Hidden alone, it is still
 *    picked, and still costs each draw its placing (sr_3d_world_draw()).
 *  - **Particles** aren't picked.
 *  - **Where**: as the last draw placed them, through sr_3d_world_t::drawn_camera. Nodes moved since
 *    are picked where they were. A node added since, or that was neither visible nor pickable, isn't
 *    picked until the next draw. Poses and sprites' frames are read as they
 *    are now, so pick before changing them for the next frame.
 *  - **Nearest hit** is determined by depth alone; layers and materials that don't test depth do
 *    not affect it. Blended objects are picked as though they were opaque.
 *
 *  It works through every node, and allocates nothing.
 *  @param world        the world. If it has never been drawn nothing is picked.
 *  @param scope        which nodes to pick. SR_3D_NODE_SCOPE_ALL for those of any scope but 0, and
 *                      0 for none.
 *  @param x            the column in the last draw's viewport, in pixels. A whole number is a
 *                      pixel's centre.
 *  @param y            the row, in pixels from 0 at the top.
 *  @param[in,out] hit  optional hit details. On input, hit->t is the maximum distance to search;
 *                      use SR_FIXED_MAX for any distance. If a nearer node is found, all hit fields
 *                      are set. The same hit can be passed through several worlds drawn with one
 *                      camera to find the nearest result. Pass NULL if only the node handle is
 *                      needed.
 *  @return the node picked, or SR_3D_WORLD_NODE_NONE with the hit as it was.
 */
sr_3d_world_node_handle_t sr_3d_world_pick(const sr_3d_world_t* world, uint32_t scope, sr_fixed_t x, sr_fixed_t y, sr_3d_hit_t* hit);

/** @} */

#ifdef  __cplusplus
}
#endif

#endif // SR_3D_SCENE_H_

// Compiled once in the file that defines SR_3D_SCENE_IMPLEMENTATION, however many of its
// includes reach this header.
#if defined(SR_3D_SCENE_IMPLEMENTATION) && !defined(SR_3D_SCENE_IMPLEMENTED_)
#define SR_3D_SCENE_IMPLEMENTED_

// As in sr_3d.h: parameters and locals can share names with the including file's globals.
#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(push)
#pragma warning(disable : 4459)
#endif

#include <string.h>

#if SR_3D_WORLD_CHUNK_NODES < 1 || SR_3D_WORLD_CHUNK_NODES > 32768 || (SR_3D_WORLD_CHUNK_NODES & (SR_3D_WORLD_CHUNK_NODES - 1)) != 0
#error "SR_3D_WORLD_CHUNK_NODES must be a power of two, from 1 to 32768"
#endif

// The index of no run: past the last free run, of a node that was removed, or where none was found.
// Past the last node to draw too. The fields' public comments give it as 0xffff.
#define SR_3D_WORLD_NO_RUN 0xffff

// The most blocks of nodes a world can have: an index is 16 bits, and SR_3D_WORLD_NO_RUN is none.
#define SR_3D_WORLD_MAX_CHUNKS (SR_3D_WORLD_NO_RUN / SR_3D_WORLD_CHUNK_NODES)

// How many animators each of a world's blocks of them holds.
#define SR_3D_WORLD_CHUNK_ANIMATORS 16

// How many of nodes' own copies each of a world's blocks of them holds.
#define SR_3D_WORLD_CHUNK_COPIES 8

// The most blocks of copies a world can have, as SR_3D_WORLD_MAX_CHUNKS.
#define SR_3D_WORLD_MAX_COPY_CHUNKS (SR_3D_WORLD_NO_RUN / SR_3D_WORLD_CHUNK_COPIES)

// A node's own copy, by its kind, of the material of one of its mesh's submeshes, or of its light or
// camera. All are in one pool, although a light or a camera needs only part of a material's
// room: they are few, and pools of their own would cost every world more.
typedef struct
{
    union
    {
        sr_3d_material_t material;
        sr_3d_node_light_t light;
        sr_3d_node_camera_t camera;
    } held;
    uint16_t next;      // The index of the node's next copy, or SR_3D_WORLD_NO_RUN. A light or camera has one.
    uint8_t submesh;    // A material's. 0 for a light or a camera.
    bool used;          // False for one that is free.
} sr_3d_world_copy_t;

// How many particle systems each of a world's blocks of them holds.
#define SR_3D_WORLD_CHUNK_PARTICLES 8

// What a sr_3d_world_particles_t is: free, with a system kept for a node to come or none; taken for a
// node that is being made, which can still fail; or a node's.
#define SR_3D_WORLD_PARTICLES_FREE 0
#define SR_3D_WORLD_PARTICLES_CLAIMED 1
#define SR_3D_WORLD_PARTICLES_LIVE 2

// A particle node's system, which the node's object points to. The system outlives the node, for
// another to use.
typedef struct
{
    sr_3d_particles_t* system;  // NULL if none was made yet, while it is free.
    uint32_t room;              // How many particles the system was made for, at least its capacity.
    uint16_t node;              // Its node's index, or while it is claimed the index in what is being made.
    uint16_t burst;             // sr_3d_node_particles_t::burst.
    uint8_t state;              // SR_3D_WORLD_PARTICLES_FREE to SR_3D_WORLD_PARTICLES_LIVE.
    bool started;               // Whether its burst was born since its node was last hidden.
    bool made;                  // While it is claimed, whether its system was made for it.
} sr_3d_world_particles_t;

// Adds count blocks, zeroed, to a pool. If one can't be allocated the pool is as it was and
// nothing is kept.
static bool sr_3d_world_pool_grow(sr_3d_world_pool_t* pool, sr_allocator_t allocator, uint32_t count)
{
    const uint32_t chunks_count = pool->chunks_count + count;
    void** chunks = pool->chunks;
    uint32_t capacity = pool->chunks_capacity;
    if (chunks_count > capacity)
    {
        if (capacity == 0) { capacity = 4; }
        while (capacity < chunks_count) { capacity *= 2; }
        chunks = (void**)allocator.allocate(allocator.data, capacity * sizeof(void*));
        if (chunks == NULL) { return false; }
        if (pool->chunks_count != 0) { memcpy(chunks, pool->chunks, pool->chunks_count * sizeof(void*)); }
    }
    for (uint32_t i = pool->chunks_count; i < chunks_count; ++i)
    {
        chunks[i] = allocator.allocate(allocator.data, pool->chunk_size);
        if (chunks[i] == NULL)
        {
            while (i > pool->chunks_count) { allocator.free(allocator.data, chunks[--i]); }
            if (chunks != pool->chunks) { allocator.free(allocator.data, chunks); }
            return false;
        }
        memset(chunks[i], 0, pool->chunk_size);
    }
    if (chunks != pool->chunks && pool->chunks != NULL) { allocator.free(allocator.data, pool->chunks); }
    pool->chunks = chunks;
    pool->chunks_capacity = capacity;
    pool->chunks_count = chunks_count;
    return true;
}

// Frees a pool's last count blocks, which nothing may be using.
static void sr_3d_world_pool_shrink(sr_3d_world_pool_t* pool, sr_allocator_t allocator, uint32_t count)
{
    assert(count <= pool->chunks_count);
    for (uint32_t i = 0; i < count; ++i) { allocator.free(allocator.data, pool->chunks[--pool->chunks_count]); }
    if (pool->chunks_count == 0 && pool->chunks != NULL)
    {
        allocator.free(allocator.data, pool->chunks);
        pool->chunks = NULL;
        pool->chunks_capacity = 0;
    }
}

static void sr_3d_world_pool_free(sr_3d_world_pool_t* pool, sr_allocator_t allocator)
{
    sr_3d_world_pool_shrink(pool, allocator, pool->chunks_count);
}

// The node at an index, which must be in the pool, removed or not.
static sr_3d_world_node_t* sr_3d_world_at(const sr_3d_world_t* world, uint32_t index)
{
    assert(index / SR_3D_WORLD_CHUNK_NODES < world->nodes.chunks_count);
    return (sr_3d_world_node_t*)world->nodes.chunks[index / SR_3D_WORLD_CHUNK_NODES] + index % SR_3D_WORLD_CHUNK_NODES;
}

static sr_3d_world_node_handle_t sr_3d_world_handle(const sr_3d_world_t* world, uint32_t index)
{
    assert(index < (1 << 16));
    return ((uint32_t)sr_3d_world_at(world, index)->generation << 16) | index;
}

// Free runs of nodes are a list in index order, each held in its first node: run_count its
// length, run the next free run. No two touch, so a run is found by first fit and one freed
// merges with its neighbours, with no memory beyond the nodes'.

// Frees the count nodes from index first on, none of which may be in a free run.
static void sr_3d_world_free_run(sr_3d_world_t* world, uint32_t first, uint32_t count)
{
    uint32_t previous = SR_3D_WORLD_NO_RUN;
    uint32_t next = world->free_run;
    while (next < first)
    {
        previous = next;
        next = sr_3d_world_at(world, next)->run;
    }
    assert(next == SR_3D_WORLD_NO_RUN || first + count <= next);
    if (next != SR_3D_WORLD_NO_RUN && first + count == next)
    {
        const sr_3d_world_node_t* after = sr_3d_world_at(world, next);
        count += after->run_count;
        next = after->run;
    }
    if (previous != SR_3D_WORLD_NO_RUN)
    {
        sr_3d_world_node_t* before = sr_3d_world_at(world, previous);
        assert(previous + before->run_count <= first);
        if (previous + before->run_count == first)
        {
            before->run_count = (uint16_t)(before->run_count + count);
            before->run = (uint16_t)next;
            return;
        }
        before->run = (uint16_t)first;
    }
    else
    {
        world->free_run = (uint16_t)first;
    }
    sr_3d_world_node_t* node = sr_3d_world_at(world, first);
    node->run_count = (uint16_t)count;
    node->run_live = 0;
    node->run = (uint16_t)next;
}

// Takes a run of count consecutive nodes, at least 1: the start of the first free run with room,
// or else new nodes at the end. They are zeroed but for their handles' part and the run's, and have no
// copies of materials, lights or cameras of their own.
// Returns the first's index, or SR_3D_WORLD_NO_RUN with the world as it was if there is no memory
// or index left for them.
static uint32_t sr_3d_world_take_run(sr_3d_world_t* world, uint32_t count)
{
    assert(count > 0);
    const uint32_t nodes_count = world->nodes.chunks_count * SR_3D_WORLD_CHUNK_NODES;
    uint32_t previous = SR_3D_WORLD_NO_RUN;
    uint32_t first = world->free_run;
    uint32_t at_end = 0;    // How many nodes are free at the end, which new ones add to.
    while (first != SR_3D_WORLD_NO_RUN)
    {
        const sr_3d_world_node_t* node = sr_3d_world_at(world, first);
        if (node->run_count >= count) { break; }
        if (first + node->run_count == nodes_count)
        {
            at_end = node->run_count;
            break;
        }
        previous = first;
        first = node->run;
    }

    if (first == SR_3D_WORLD_NO_RUN || at_end != 0)
    {
        if (count > SR_3D_WORLD_NO_RUN) { return SR_3D_WORLD_NO_RUN; }
        const uint32_t chunks = (count - at_end + SR_3D_WORLD_CHUNK_NODES - 1) / SR_3D_WORLD_CHUNK_NODES;
        if (world->nodes.chunks_count + chunks > SR_3D_WORLD_MAX_CHUNKS) { return SR_3D_WORLD_NO_RUN; }
        if (!sr_3d_world_pool_grow(&world->nodes, world->allocator, chunks)) { return SR_3D_WORLD_NO_RUN; }
        for (uint32_t i = 0; i < chunks * SR_3D_WORLD_CHUNK_NODES; ++i) { sr_3d_world_at(world, nodes_count + i)->generation = 1; }
        sr_3d_world_free_run(world, nodes_count, chunks * SR_3D_WORLD_CHUNK_NODES);
        first = nodes_count - at_end;
    }

    // What is left of the free run stays free, in its place in the list.
    const sr_3d_world_node_t* taken = sr_3d_world_at(world, first);
    uint32_t next = taken->run;
    if (taken->run_count > count)
    {
        sr_3d_world_node_t* rest = sr_3d_world_at(world, first + count);
        rest->run_count = (uint16_t)(taken->run_count - count);
        rest->run_live = 0;
        rest->run = (uint16_t)next;
        next = first + count;
    }
    if (previous != SR_3D_WORLD_NO_RUN) { sr_3d_world_at(world, previous)->run = (uint16_t)next; }
    else { world->free_run = (uint16_t)next; }

    for (uint32_t i = first; i < first + count; ++i)
    {
        sr_3d_world_node_t* node = sr_3d_world_at(world, i);
        const uint16_t generation = node->generation;
        memset(node, 0, sizeof(*node));
        node->generation = generation;
        node->run = (uint16_t)first;
        node->first_copy = SR_3D_WORLD_NO_RUN;
    }
    sr_3d_world_node_t* node = sr_3d_world_at(world, first);
    node->run_count = (uint16_t)count;
    node->run_live = (uint16_t)count;
    return first;
}

// The copy at an index, which must be in the pool, free or not.
static sr_3d_world_copy_t* sr_3d_world_copy_at(const sr_3d_world_t* world, uint32_t index)
{
    assert(index / SR_3D_WORLD_CHUNK_COPIES < world->copies.chunks_count);
    return (sr_3d_world_copy_t*)world->copies.chunks[index / SR_3D_WORLD_CHUNK_COPIES] + index % SR_3D_WORLD_CHUNK_COPIES;
}

// Adds blocks of copies until at least count are free. Returns how many blocks, or -1 with the
// pool as it was if one can't be allocated or there is no index left for it.
static int32_t sr_3d_world_reserve_copies(sr_3d_world_t* world, uint32_t count)
{
    const uint32_t copies_count = world->copies.chunks_count * SR_3D_WORLD_CHUNK_COPIES;
    for (uint32_t i = 0; i < copies_count && count > 0; ++i)
    {
        if (!sr_3d_world_copy_at(world, i)->used) { --count; }
    }
    const uint32_t chunks = (count + SR_3D_WORLD_CHUNK_COPIES - 1) / SR_3D_WORLD_CHUNK_COPIES;
    if (world->copies.chunks_count + chunks > SR_3D_WORLD_MAX_COPY_CHUNKS) { return -1; }
    if (chunks != 0 && !sr_3d_world_pool_grow(&world->copies, world->allocator, chunks)) { return -1; }
    return (int32_t)chunks;
}

// A node's own copy of a submesh's material, or NULL if it shares its mesh's.
static sr_3d_material_t* sr_3d_world_find_material(const sr_3d_world_t* world, const sr_3d_world_node_t* node, uint32_t submesh)
{
    for (uint32_t i = node->first_copy; i != SR_3D_WORLD_NO_RUN;)
    {
        sr_3d_world_copy_t* own = sr_3d_world_copy_at(world, i);
        if (own->submesh == submesh) { return &own->held.material; }
        i = own->next;
    }
    return NULL;
}

// Gives a node its own copy of a submesh's material, or of its light or camera, unless it has one. One
// must be free, at from or after it. Returns where to look for the next free one from.
static uint32_t sr_3d_world_make_copy(const sr_3d_world_t* world, sr_3d_world_node_t* node, uint32_t submesh, uint32_t from)
{
    const bool is_mesh = node->kind == SR_3D_NODE_KIND_MESH;
    assert(is_mesh || node->kind == SR_3D_NODE_KIND_LIGHT || node->kind == SR_3D_NODE_KIND_CAMERA);
    if (is_mesh ? sr_3d_world_find_material(world, node, submesh) != NULL : node->first_copy != SR_3D_WORLD_NO_RUN) { return from; }
    while (sr_3d_world_copy_at(world, from)->used) { ++from; }
    sr_3d_world_copy_t* own = sr_3d_world_copy_at(world, from);
    if (is_mesh)
    {
        const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)node->object;
        assert(submesh < mesh->submeshes_count && mesh->submeshes[submesh].material != NULL);
        own->held.material = *mesh->submeshes[submesh].material;
    }
    else if (node->kind == SR_3D_NODE_KIND_LIGHT)
    {
        own->held.light = *(const sr_3d_node_light_t*)node->object;
        node->object = &own->held.light;
    }
    else
    {
        own->held.camera = *(const sr_3d_node_camera_t*)node->object;
        node->object = &own->held.camera;
    }
    own->submesh = is_mesh ? (uint8_t)submesh : 0;
    own->used = true;
    own->next = node->first_copy;
    node->first_copy = (uint16_t)from;
    return from + 1;
}

// Gives a mesh node's own copies of materials as sr_3d_draw_mesh_args_t::materials takes them, in
// materials, which has room for SR_3D_MESH_MAX_SUBMESHES. NULL if it has none.
static const sr_3d_material_t* const* sr_3d_world_own_materials(const sr_3d_world_t* world, const sr_3d_world_node_t* node, const sr_3d_material_t** materials)
{
    if (node->first_copy == SR_3D_WORLD_NO_RUN) { return NULL; }
    const uint32_t submeshes_count = ((const sr_3d_mesh_t*)node->object)->submeshes_count;
    for (uint32_t i = 0; i < submeshes_count; ++i) { materials[i] = NULL; }
    for (uint32_t i = node->first_copy; i != SR_3D_WORLD_NO_RUN;)
    {
        const sr_3d_world_copy_t* own = sr_3d_world_copy_at(world, i);
        materials[own->submesh] = &own->held.material;
        i = own->next;
    }
    return materials;
}

static sr_3d_world_particles_t* sr_3d_world_particles_at(const sr_3d_world_t* world, uint32_t index)
{
    assert(index / SR_3D_WORLD_CHUNK_PARTICLES < world->particles.chunks_count);
    return (sr_3d_world_particles_t*)world->particles.chunks[index / SR_3D_WORLD_CHUNK_PARTICLES] + index % SR_3D_WORLD_CHUNK_PARTICLES;
}

// How many particles a node's system needs room for.
static uint32_t sr_3d_node_particles_capacity(const sr_3d_node_particles_t* particles)
{
    if (particles->capacity != 0) { return particles->capacity; }
    const sr_3d_particles_emitter_t* emitter = &particles->emitter;
    const int64_t alive = (int64_t)emitter->rate * (emitter->lifetime + emitter->lifetime_variation);
    const uint32_t count = (uint32_t)((alive + ((int64_t)1 << (2 * SR_FIXED_SHIFT)) - 1) >> (2 * SR_FIXED_SHIFT)) + particles->burst;
    return count != 0 ? count : 1;
}

// Claims a system for a node that is being made, by its index in that: the smallest free one with
// room, or a new one. False if it can't be allocated: sr_3d_world_release_particles() then.
static bool sr_3d_world_claim_particles(sr_3d_world_t* world, const sr_3d_node_particles_t* from, uint32_t node)
{
    const uint32_t capacity = sr_3d_node_particles_capacity(from);
    const uint32_t particles_count = world->particles.chunks_count * SR_3D_WORLD_CHUNK_PARTICLES;
    sr_3d_world_particles_t* best = NULL;
    sr_3d_world_particles_t* empty = NULL;
    for (uint32_t i = 0; i < particles_count; ++i)
    {
        sr_3d_world_particles_t* particles = sr_3d_world_particles_at(world, i);
        if (particles->state != SR_3D_WORLD_PARTICLES_FREE) { continue; }
        if (particles->system == NULL) { empty = particles; }
        else if (particles->room >= capacity && (best == NULL || particles->room < best->room)) { best = particles; }
    }
    if (best == NULL)
    {
        if (empty == NULL)
        {
            if (!sr_3d_world_pool_grow(&world->particles, world->allocator, 1)) { return false; }
            empty = sr_3d_world_particles_at(world, particles_count);
        }
        empty->system = sr_3d_particles_create(&from->emitter, capacity, 0, world->allocator);
        if (empty->system == NULL) { return false; }
        empty->room = capacity;
        empty->made = true;
        best = empty;
    }
    best->state = SR_3D_WORLD_PARTICLES_CLAIMED;
    best->node = (uint16_t)node;
    return true;
}

// Undoes every claim, and takes the pool back to a number of blocks that it had before them.
static void sr_3d_world_release_particles(sr_3d_world_t* world, uint32_t chunks_count)
{
    const uint32_t particles_count = world->particles.chunks_count * SR_3D_WORLD_CHUNK_PARTICLES;
    for (uint32_t i = 0; i < particles_count; ++i)
    {
        sr_3d_world_particles_t* particles = sr_3d_world_particles_at(world, i);
        if (particles->state != SR_3D_WORLD_PARTICLES_CLAIMED) { continue; }
        if (particles->made)
        {
            sr_3d_particles_destroy(particles->system);
            particles->system = NULL;
            particles->made = false;
        }
        particles->state = SR_3D_WORLD_PARTICLES_FREE;
    }
    sr_3d_world_pool_shrink(&world->particles, world->allocator, world->particles.chunks_count - chunks_count);
}

// Gives the systems claimed to their nodes, whose indices are from first on. Each node holds what it
// was made from until then.
static void sr_3d_world_settle_particles(sr_3d_world_t* world, uint32_t first)
{
    const uint32_t particles_count = world->particles.chunks_count * SR_3D_WORLD_CHUNK_PARTICLES;
    for (uint32_t i = 0; i < particles_count; ++i)
    {
        sr_3d_world_particles_t* particles = sr_3d_world_particles_at(world, i);
        if (particles->state != SR_3D_WORLD_PARTICLES_CLAIMED) { continue; }
        particles->node = (uint16_t)(first + particles->node);
        sr_3d_world_node_t* node = sr_3d_world_at(world, particles->node);
        assert(node->kind == SR_3D_NODE_KIND_PARTICLES);
        const sr_3d_node_particles_t* from = (const sr_3d_node_particles_t*)node->object;
        particles->burst = from->burst;
        particles->state = SR_3D_WORLD_PARTICLES_LIVE;
        particles->started = false;
        particles->made = false;
        // As sr_3d_particles_create() leaves one, in case it was another node's.
        sr_3d_particles_t* system = particles->system;
        system->emitter = from->emitter;
        sr_3d_transform_identity(&system->transform);
        system->count = 0;
        system->capacity = sr_3d_node_particles_capacity(from);
        system->births = 0;
        system->random = world->particles_started++;
        memset(system->remainders, 0, sizeof(system->remainders));
        node->object = system;
    }
}

// Ends a node: its handle names nothing from here on, and its animators, copies and particle system are free. Its run is
// freed with its last node, so until then no other node takes its place. Unlinking it from the tree is the caller's.
static void sr_3d_world_end_node(sr_3d_world_t* world, uint32_t index)
{
    sr_3d_world_node_t* node = sr_3d_world_at(world, index);
    node->generation = node->generation == UINT16_MAX ? 1 : (uint16_t)(node->generation + 1);
    for (sr_3d_world_animator_t* animator = node->animator; animator != NULL; animator = animator->next) { animator->animation = NULL; }
    node->animator = NULL;
    for (uint32_t i = node->first_copy; i != SR_3D_WORLD_NO_RUN;)
    {
        sr_3d_world_copy_t* own = sr_3d_world_copy_at(world, i);
        own->used = false;
        i = own->next;
    }
    node->first_copy = SR_3D_WORLD_NO_RUN;
    if (node->kind == SR_3D_NODE_KIND_LIGHT)
    {
        uint16_t* link = &world->first_light;
        while (*link != index) { link = &sr_3d_world_at(world, *link)->next_drawn; }
        *link = node->next_drawn;
    }
    else if (node->kind == SR_3D_NODE_KIND_PARTICLES)
    {
        uint32_t i = 0;
        while (sr_3d_world_particles_at(world, i)->system != node->object) { ++i; }
        sr_3d_world_particles_at(world, i)->state = SR_3D_WORLD_PARTICLES_FREE;
    }
    const uint32_t first = node->run;
    node->run = SR_3D_WORLD_NO_RUN; // Its place can outlive it: sr_3d_world_run_node() reads this.
    sr_3d_world_node_t* run = sr_3d_world_at(world, first);
    assert(run->run_live > 0);
    if (--run->run_live == 0) { sr_3d_world_free_run(world, first, run->run_count); }
}

sr_3d_world_node_t* sr_3d_world_node(const sr_3d_world_t* world, sr_3d_world_node_handle_t node)
{
    assert(world != NULL);
    const uint32_t index = node & 0xffff;
    if (index >= world->nodes.chunks_count * SR_3D_WORLD_CHUNK_NODES) { return NULL; }
    sr_3d_world_node_t* found = sr_3d_world_at(world, index);
    return found->generation == node >> 16 ? found : NULL;
}

// A node that must not have been removed.
static sr_3d_world_node_t* sr_3d_world_live_node(const sr_3d_world_t* world, sr_3d_world_node_handle_t node)
{
    sr_3d_world_node_t* found = sr_3d_world_node(world, node);
    assert(found != NULL);
    return found;
}

// Sets a taken node to the defaults, with no parent. A light joins the world's list of them, which
// is in the order of their indices.
static void sr_3d_world_init_node(sr_3d_world_t* world, uint32_t index, uint32_t kind, const void* object)
{
    sr_3d_world_node_t* node = sr_3d_world_at(world, index);
    assert(kind <= SR_3D_NODE_KIND_PARTICLES && (object == NULL) == (kind == SR_3D_NODE_KIND_GROUP));
    node->placement.rotation.w = SR_3D_QUATERNION_ONE;
    for (uint32_t i = 0; i < 3; ++i) { node->placement.scale[i] = SR_FIXED_1; }
    node->scope = SR_3D_NODE_SCOPE_ALL;
    node->visible = true;
    node->pickable = true;
    node->bone = SR_3D_WORLD_NODE_NO_BONE;
    node->kind = (uint8_t)kind;
    node->object = object;
    sr_3d_transform_identity(&node->world);
    if (kind == SR_3D_NODE_KIND_LIGHT)
    {
        uint16_t* link = &world->first_light;
        while (*link < index) { link = &sr_3d_world_at(world, *link)->next_drawn; }
        node->next_drawn = *link;
        *link = (uint16_t)index;
    }
}

// Puts a node that is linked to no parent first among a parent's children.
static void sr_3d_world_link(const sr_3d_world_t* world, sr_3d_world_node_handle_t node, sr_3d_world_node_handle_t parent, uint32_t bone)
{
    sr_3d_world_node_t* child = sr_3d_world_live_node(world, node);
    sr_3d_world_node_t* above = sr_3d_world_live_node(world, parent);
    assert(bone == SR_3D_WORLD_NODE_NO_BONE || (above->kind == SR_3D_NODE_KIND_MESH && ((const sr_3d_mesh_t*)above->object)->skin != NULL
        && bone < ((const sr_3d_mesh_t*)above->object)->skin->bones_count));
    child->bone = (uint8_t)bone;
    child->parent = parent;
    child->next_sibling = above->first_child;
    child->placed_from.scale[0] = 0;
    above->first_child = node;
}

// Takes a node out of its parent's children. Its own links stay as they were.
static void sr_3d_world_unlink(const sr_3d_world_t* world, sr_3d_world_node_handle_t node)
{
    const sr_3d_world_node_t* child = sr_3d_world_live_node(world, node);
    sr_3d_world_node_handle_t* link = &sr_3d_world_live_node(world, child->parent)->first_child;
    while (*link != node) { link = &sr_3d_world_live_node(world, *link)->next_sibling; }
    *link = child->next_sibling;
}

// The scope that a node, a camera or a light is stored with: 0 is all.
static uint32_t sr_3d_node_scope(uint32_t scope)
{
    return scope != 0 ? scope : SR_3D_NODE_SCOPE_ALL;
}

// What a prefab's node holds, by its kind, or NULL for a group.
static const void* sr_3d_prefab_object(const sr_3d_prefab_t* prefab, const sr_3d_node_t* node)
{
    switch (node->kind)
    {
    case SR_3D_NODE_KIND_MESH: assert(node->object < prefab->meshes_count); return prefab->meshes[node->object];
    case SR_3D_NODE_KIND_SPRITE: assert(node->object < prefab->sprites_count); return prefab->sprites[node->object];
    case SR_3D_NODE_KIND_CAMERA: assert(node->object < prefab->cameras_count); return &prefab->cameras[node->object];
    case SR_3D_NODE_KIND_LIGHT: assert(node->object < prefab->lights_count); return &prefab->lights[node->object];
    case SR_3D_NODE_KIND_PARTICLES: assert(node->object < prefab->particles_count); return &prefab->particles[node->object];
    default: return NULL;
    }
}

// An instance's node by its prefab's index, 0 its group, or NULL if it was removed. Its place is
// still the instance's while any node of the instance is there.
static sr_3d_world_node_t* sr_3d_world_run_node(const sr_3d_world_t* world, sr_3d_world_node_handle_t instance, uint32_t index)
{
    sr_3d_world_node_t* node = sr_3d_world_at(world, (instance & 0xffff) + index);
    return node->run != SR_3D_WORLD_NO_RUN ? node : NULL;
}

// The animator at an index, which must be in the pool, free or not.
static sr_3d_world_animator_t* sr_3d_world_animator_at(const sr_3d_world_t* world, uint32_t index)
{
    assert(index / SR_3D_WORLD_CHUNK_ANIMATORS < world->animators.chunks_count);
    return (sr_3d_world_animator_t*)world->animators.chunks[index / SR_3D_WORLD_CHUNK_ANIMATORS] + index % SR_3D_WORLD_CHUNK_ANIMATORS;
}

// What a channel changes, without SR_3D_NODE_CHANNEL_STEPPED.
static inline uint32_t sr_3d_node_channel_property(const sr_3d_node_channel_t* channel)
{
    return channel->property & ~(uint32_t)SR_3D_NODE_CHANNEL_STEPPED;
}

// Whether a channel's property is of what a node holds, a material, a light or a camera, which the
// node then needs a copy of, not of the node itself. A particle node's emitter is its own already.
static bool sr_3d_node_channel_needs_copy(const sr_3d_node_channel_t* channel)
{
    const uint32_t property = sr_3d_node_channel_property(channel);
    return property >= SR_3D_NODE_CHANNEL_EMISSIVE && property <= SR_3D_NODE_CHANNEL_CAMERA_PLANES;
}

// A node's own copy of what a channel changes, its particle system for its emitter, or NULL if it
// has none.
static void* sr_3d_world_find_copy(const sr_3d_world_t* world, const sr_3d_world_node_t* node, const sr_3d_node_channel_t* channel)
{
    const uint32_t property = sr_3d_node_channel_property(channel);
    if (property <= SR_3D_NODE_CHANNEL_TEXCOORD_OFFSET) { return sr_3d_world_find_material(world, node, channel->submesh); }
    if (property >= SR_3D_NODE_CHANNEL_PARTICLES_RATE)
    {
        assert(node->kind == SR_3D_NODE_KIND_PARTICLES);
        return (void*)node->object;
    }
    assert(node->kind == (property == SR_3D_NODE_CHANNEL_LIGHT_COLOR ? SR_3D_NODE_KIND_LIGHT : SR_3D_NODE_KIND_CAMERA));
    return node->first_copy != SR_3D_WORLD_NO_RUN ? (void*)&sr_3d_world_copy_at(world, node->first_copy)->held : NULL;
}

// Writes a channel's values, part way from one key frame's to another's, into a node's own copy of a
// material, a light or a camera, or its particle system, or nothing if it is NULL. Returns how many values the channel has.
static uint32_t sr_3d_world_write_copy(void* copy, uint32_t property, const int32_t* from, const int32_t* to, sr_fixed_t blend)
{
    // From SR_3D_NODE_CHANNEL_EMISSIVE on.
    static const struct { uint8_t offset, count; } fields[] =
    {
        { offsetof(sr_3d_material_t, emissive), 3 },
        { offsetof(sr_3d_material_t, diffuse), 3 },
        { offsetof(sr_3d_material_t, specular), 3 },
        { offsetof(sr_3d_material_t, shininess), 1 },
        { offsetof(sr_3d_material_t, transparency), 1 },
        { offsetof(sr_3d_material_t, texcoord_scale), 2 },
        { offsetof(sr_3d_material_t, texcoord_offset), 2 },
        { offsetof(sr_3d_node_light_t, color), 3 },
        { offsetof(sr_3d_node_camera_t, fovy), 1 },
        { offsetof(sr_3d_node_camera_t, near), 2 }, // And far, after it.
        { offsetof(sr_3d_particles_t, emitter) + offsetof(sr_3d_particles_emitter_t, rate), 1 },
        { offsetof(sr_3d_particles_t, emitter) + offsetof(sr_3d_particles_emitter_t, velocity), 3 },
        { offsetof(sr_3d_particles_t, emitter) + offsetof(sr_3d_particles_emitter_t, scale_birth), 2 }, // And scale_death.
    };
    assert(property >= SR_3D_NODE_CHANNEL_EMISSIVE && property <= SR_3D_NODE_CHANNEL_PARTICLES_SCALES);
    const uint32_t field = property - SR_3D_NODE_CHANNEL_EMISSIVE;
    const uint32_t count = fields[field].count;
    if (copy == NULL) { return count; }
    sr_fixed_t* values = (sr_fixed_t*)(void*)((uint8_t*)copy + fields[field].offset);
    sr_3d_linear_interpolate(values, from, to, blend, count);
    if (property == SR_3D_NODE_CHANNEL_TEXCOORD_SCALE)
    {
        // As a node's scale. 0 would stand for 1.
        for (uint32_t k = 0; k < count; ++k) { if (values[k] == 0) { values[k] = 1; } }
    }
    else if (property == SR_3D_NODE_CHANNEL_CAMERA_PLANES && values[1] - values[0] < SR_FIXED_1 / 64)
    {
        // Each is rounded, which can bring them closer than sr_3d_orthographic_init() takes.
        values[1] = values[0] + SR_FIXED_1 / 64;
    }
    return count;
}

// Writes a stepped channel's values, a key frame's as they are, into its node, or nothing if that is
// NULL. Returns how many values the channel has.
static SR_NOINLINE uint32_t sr_3d_world_write_stepped(const sr_3d_world_t* world, sr_3d_world_node_t* node, const sr_3d_node_channel_t* channel, const int32_t* values)
{
    const uint32_t property = sr_3d_node_channel_property(channel);
    if (property >= SR_3D_NODE_CHANNEL_EMISSIVE)
    {
        return sr_3d_world_write_copy(node != NULL ? sr_3d_world_find_copy(world, node, channel) : NULL, property, values, values, 0);
    }
    static const uint8_t counts[SR_3D_NODE_CHANNEL_EMISSIVE] = { 3, 4, 3, 1, 1, 1, 1 };
    if (node == NULL) { return counts[property]; }
    switch (property)
    {
    case SR_3D_NODE_CHANNEL_TRANSLATION: memcpy(node->placement.position, values, sizeof(node->placement.position)); break;
    case SR_3D_NODE_CHANNEL_ROTATION: node->placement.rotation = (sr_3d_quaternion_t) { values[0], values[1], values[2], values[3] }; break;
    case SR_3D_NODE_CHANNEL_SCALE: memcpy(node->placement.scale, values, sizeof(node->placement.scale)); break;
    case SR_3D_NODE_CHANNEL_VISIBLE: node->visible = values[0] != 0; break;
    case SR_3D_NODE_CHANNEL_FADE: node->fade = (uint8_t)values[0]; break;
    case SR_3D_NODE_CHANNEL_FRAME: node->frame = (uint16_t)values[0]; break;
    default: node->pickable = values[0] != 0; break;
    }
    return counts[property];
}

// Writes an animation's values as its animator has them into an instance's nodes, given by its
// group's index.
static void sr_3d_world_write_channels(const sr_3d_world_t* world, const sr_3d_prefab_animation_t* animation, uint32_t group, const sr_3d_animator_t* animator)
{
    if (animation->channels_count == 0) { return; } // It only poses skins: it needs no frames.
    sr_3d_pose_t animator_pose;
    sr_3d_animator_pose(animator, &animator_pose);
    const sr_3d_pose_t* pose = &animator_pose;
    const uint32_t stepped_frame = animator->blend_duration > 0 ? animator->stepped_frame : pose->frame;
    assert(pose->frame < animation->frames_count && pose->next_frame < animation->frames_count && stepped_frame < animation->frames_count);
    const int32_t* from = animation->frames + (size_t)pose->frame * animation->values_count;
    const int32_t* to = animation->frames + (size_t)pose->next_frame * animation->values_count;
    // Where the values of what steps are, from those to blend from: 0 but in a blend.
    const int32_t stepped = ((int32_t)stepped_frame - pose->frame) * (int32_t)animation->values_count;
    for (uint32_t i = 0; i < animation->channels_count; ++i)
    {
        const sr_3d_node_channel_t* channel = &animation->channels[i];
        assert(channel->node != 0);
        sr_3d_world_node_t* node = sr_3d_world_run_node(world, group, channel->node);
        uint32_t count = 1;
        switch (channel->property)
        {
        case SR_3D_NODE_CHANNEL_TRANSLATION:
            count = 3;
            if (node != NULL) { sr_3d_linear_interpolate(node->placement.position, from, to, pose->blend, 3); }
            break;
        case SR_3D_NODE_CHANNEL_ROTATION:
            count = 4;
            if (node != NULL)
            {
                const sr_3d_quaternion_t a = { from[0], from[1], from[2], from[3] };
                const sr_3d_quaternion_t b = { to[0], to[1], to[2], to[3] };
                sr_3d_quaternion_interpolate(&node->placement.rotation, &a, &b, pose->blend);
            }
            break;
        case SR_3D_NODE_CHANNEL_SCALE:
            count = 3;
            if (node != NULL)
            {
                sr_fixed_t* scale = node->placement.scale;
                sr_3d_linear_interpolate(scale, from, to, pose->blend, 3);
                // No key frame's is 0, which a placement can't have, but a blend into a mirrored one
                // can pass through it.
                for (uint32_t k = 0; k < 3; ++k) { if (scale[k] == 0) { scale[k] = 1; } }
            }
            break;
        case SR_3D_NODE_CHANNEL_VISIBLE:
            if (node != NULL) { node->visible = from[stepped] != 0; }
            break;
        case SR_3D_NODE_CHANNEL_FADE:
            if (node != NULL)
            {
                sr_fixed_t fade;
                sr_3d_linear_interpolate(&fade, from, to, pose->blend, 1);
                node->fade = (uint8_t)fade;
            }
            break;
        case SR_3D_NODE_CHANNEL_FRAME:
            if (node != NULL) { node->frame = (uint16_t)from[stepped]; }
            break;
        case SR_3D_NODE_CHANNEL_PICKABLE:
            if (node != NULL) { node->pickable = from[stepped] != 0; }
            break;
        default:
            // Stepped channels are told apart here alone, and written by a function of their own: a
            // test or another variable for every channel makes sr_3d_world_advance() 2% slower.
            count = channel->property >= SR_3D_NODE_CHANNEL_STEPPED ? sr_3d_world_write_stepped(world, node, channel, from + stepped)
                : sr_3d_world_write_copy(node != NULL ? sr_3d_world_find_copy(world, node, channel) : NULL, channel->property, from, to, pose->blend);
            break;
        }
        from += count;
        to += count;
    }
}

// Gives the animator that a posed skin's mesh would have of its own: the one that poses it, with
// the mesh's clips and key frames.
static sr_3d_animator_t sr_3d_world_posed_skin_animator(const sr_3d_world_animator_t* animator, const sr_3d_world_node_t* node)
{
    const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)node->object;
    sr_3d_animator_t own = animator->animator;
    own.clips = mesh->clips;
    own.clips_count = mesh->clips_count;
    own.blend_frame = node->held_frame;
    return own;
}

// Likewise the animator that an animation after its node's first would have of its own.
static sr_3d_animator_t sr_3d_world_following_animator(const sr_3d_world_animator_t* animator, const sr_3d_world_animator_t* follower)
{
    sr_3d_animator_t own = animator->animator;
    own.clips = follower->animator.clips;
    own.clips_count = follower->animator.clips_count;
    own.blend_frame = follower->animator.blend_frame;
    own.stepped_frame = follower->animator.stepped_frame;
    return own;
}

// Writes what the clip of a node's first animator, and of those that follow it, has at its time
// into its instance's nodes and the skins that they pose.
static void sr_3d_world_write_animator(const sr_3d_world_t* world, const sr_3d_world_animator_t* animator)
{
    assert(animator->group != SR_3D_WORLD_NO_RUN);
    sr_3d_world_write_channels(world, animator->animation, animator->group, &animator->animator);
    for (const sr_3d_world_animator_t* follower = animator->next; follower != NULL; follower = follower->next)
    {
        const sr_3d_animator_t own = sr_3d_world_following_animator(animator, follower);
        sr_3d_world_write_channels(world, follower->animation, animator->group, &own);
    }
    for (uint32_t i = animator->first_posed_skin; i != SR_3D_WORLD_NO_RUN;)
    {
        sr_3d_world_node_t* node = sr_3d_world_at(world, i);
        if (node->run != SR_3D_WORLD_NO_RUN)
        {
            const sr_3d_animator_t own = sr_3d_world_posed_skin_animator(animator, node);
            sr_3d_animator_pose(&own, &node->pose);
        }
        i = node->next_posed_skin;
    }
}

// Adds blocks of animators until at least count are free. Returns how many blocks, or -1 with
// the pool as it was if one can't be allocated.
static int32_t sr_3d_world_reserve_animators(sr_3d_world_t* world, uint32_t count)
{
    const uint32_t animators_count = world->animators.chunks_count * SR_3D_WORLD_CHUNK_ANIMATORS;
    for (uint32_t i = 0; i < animators_count && count > 0; ++i)
    {
        if (sr_3d_world_animator_at(world, i)->animation == NULL) { --count; }
    }
    const uint32_t chunks = (count + SR_3D_WORLD_CHUNK_ANIMATORS - 1) / SR_3D_WORLD_CHUNK_ANIMATORS;
    if (chunks != 0 && !sr_3d_world_pool_grow(&world->animators, world->allocator, chunks)) { return -1; }
    return (int32_t)chunks;
}

// Gives the clips that one of a prefab's animations plays, and how many: its own, or with neither
// clips nor channels those of the first mesh whose skin it poses. 0 if there are none to play.
static uint32_t sr_3d_prefab_animation_clips(const sr_3d_prefab_t* prefab, uint32_t index, const sr_3d_animation_clip_t** clips)
{
    const sr_3d_prefab_animation_t* animation = &prefab->animations[index];
    *clips = animation->clips;
    if (animation->clips_count != 0 || animation->channels_count != 0) { return animation->clips_count; }
    for (uint32_t i = 1; i < prefab->nodes_count; ++i)
    {
        const sr_3d_node_t* node = &prefab->nodes[i];
        if ((node->flags & SR_3D_NODE_SKIN_POSED_BY_ANIMATION) == 0 || node->animation != index) { continue; }
        assert(node->kind == SR_3D_NODE_KIND_MESH && node->object < prefab->meshes_count);
        const sr_3d_mesh_t* mesh = prefab->meshes[node->object];
        *clips = mesh->clips;
        return mesh->clips_count;
    }
    return 0;
}

// How many copies an instance needs for its animations to change, at most: one that two animations
// change counts for each.
static uint32_t sr_3d_prefab_copies_count(const sr_3d_prefab_t* prefab)
{
    uint32_t count = 0;
    for (uint32_t i = 0; i < prefab->animations_count; ++i)
    {
        const sr_3d_prefab_animation_t* animation = &prefab->animations[i];
        if (animation->clips_count == 0) { continue; }
        for (uint32_t c = 0; c < animation->channels_count; ++c)
        {
            const sr_3d_node_channel_t* channel = &animation->channels[c];
            if (!sr_3d_node_channel_needs_copy(channel)) { continue; }
            // The channels of one copy are mostly together, so the last ones first.
            uint32_t before = c;
            while (before > 0)
            {
                const sr_3d_node_channel_t* other = &animation->channels[before - 1];
                if (sr_3d_node_channel_needs_copy(other) && other->node == channel->node && other->submesh == channel->submesh) { break; }
                --before;
            }
            count += before == 0 ? 1 : 0;
        }
    }
    return count;
}

// Gives a new instance its animators and the copies that they change, all reserved, and starts them.
static void sr_3d_world_start_animators(sr_3d_world_t* world, const sr_3d_prefab_t* prefab, uint32_t group)
{
    uint32_t next = 0;
    uint32_t next_copy = 0;
    // Each is linked before its node's others, so the last goes first for the first to lead.
    for (uint32_t i = prefab->animations_count; i-- > 0;)
    {
        const sr_3d_prefab_animation_t* animation = &prefab->animations[i];
        const sr_3d_animation_clip_t* clips;
        const uint32_t clips_count = sr_3d_prefab_animation_clips(prefab, i, &clips);
        if (clips_count == 0) { continue; }
        while (sr_3d_world_animator_at(world, next)->animation != NULL) { ++next; }
        sr_3d_world_animator_t* animator = sr_3d_world_animator_at(world, next);
        sr_3d_animator_init(&animator->animator, clips, clips_count, 0);
        animator->animation = animation;
        animator->group = (uint16_t)group;
        animator->first_posed_skin = SR_3D_WORLD_NO_RUN;
        assert(animation->node == 0 || animation->node < prefab->nodes_count);
        sr_3d_world_node_t* node = sr_3d_world_run_node(world, group, animation->node);
        assert(node->animator == NULL || node->animator->animator.clips_count == clips_count);
        animator->next = node->animator;
        if (animator->next != NULL) { animator->next->group = SR_3D_WORLD_NO_RUN; }
        node->animator = animator;
        for (uint32_t c = 0; c < animation->channels_count; ++c)
        {
            const sr_3d_node_channel_t* channel = &animation->channels[c];
            if (!sr_3d_node_channel_needs_copy(channel)) { continue; }
            assert(channel->node != 0 && channel->node < prefab->nodes_count);
            next_copy = sr_3d_world_make_copy(world, sr_3d_world_run_node(world, group, channel->node), channel->submesh, next_copy);
        }
    }
    for (uint32_t i = 0; i < prefab->nodes_count; ++i)
    {
        const sr_3d_node_t* from = &prefab->nodes[i];
        if ((from->flags & SR_3D_NODE_SKIN_POSED_BY_ANIMATION) == 0) { continue; }
        const sr_3d_prefab_animation_t* animation = &prefab->animations[from->animation];
        sr_3d_world_animator_t* animator = sr_3d_world_run_node(world, group, animation->node)->animator;
        const sr_3d_world_animator_t* posing = animator;
        while (posing != NULL && posing->animation != animation) { posing = posing->next; }
        if (posing == NULL) { continue; } // The animation has no clips.
        assert(prefab->meshes[from->object]->clips_count >= animator->animator.clips_count);
        sr_3d_world_run_node(world, group, i)->next_posed_skin = animator->first_posed_skin;
        animator->first_posed_skin = (uint16_t)(group + i);
    }
    // Once every one has its skins. A node's first writes the others' too.
    for (uint32_t i = 0; i < prefab->animations_count; ++i)
    {
        const sr_3d_prefab_animation_t* animation = &prefab->animations[i];
        const sr_3d_world_animator_t* animator = sr_3d_world_run_node(world, group, animation->node)->animator;
        if (animator != NULL && animator->animation == animation) { sr_3d_world_write_animator(world, animator); }
    }
}

// Makes an instance, or a group alone with no prefab, linked to no parent. Reserving its animators,
// copies and particle systems and taking its run are all that can fail.
static sr_3d_world_node_handle_t sr_3d_world_make_instance(sr_3d_world_t* world, const sr_3d_prefab_t* prefab)
{
    // The group takes the place of the prefab's node 0.
    static const sr_3d_node_t unset = { { { 0 } } };
    const uint32_t nodes_count = prefab != NULL && prefab->nodes_count != 0 ? prefab->nodes_count : 1;
    assert(nodes_count == 1 || memcmp(&prefab->nodes[0], &unset, sizeof(unset)) == 0);
    SR_UNUSED(unset);
    uint32_t animators_count = 0;
    for (uint32_t i = 0; prefab != NULL && i < prefab->animations_count; ++i)
    {
        const sr_3d_animation_clip_t* clips;
        animators_count += sr_3d_prefab_animation_clips(prefab, i, &clips) != 0 ? 1 : 0;
    }
    const int32_t animator_chunks = sr_3d_world_reserve_animators(world, animators_count);
    if (animator_chunks < 0) { return SR_3D_WORLD_NODE_NONE; }
    const int32_t copy_chunks = sr_3d_world_reserve_copies(world, prefab != NULL ? sr_3d_prefab_copies_count(prefab) : 0);
    const uint32_t particle_chunks = world->particles.chunks_count;
    bool reserved = copy_chunks >= 0;
    for (uint32_t i = 1; reserved && i < nodes_count && prefab->particles_count != 0; ++i)
    {
        const sr_3d_node_t* node = &prefab->nodes[i];
        if (node->kind != SR_3D_NODE_KIND_PARTICLES) { continue; }
        reserved = sr_3d_world_claim_particles(world, (const sr_3d_node_particles_t*)sr_3d_prefab_object(prefab, node), i);
    }
    const uint32_t group = !reserved ? SR_3D_WORLD_NO_RUN : sr_3d_world_take_run(world, nodes_count);
    if (group == SR_3D_WORLD_NO_RUN)
    {
        sr_3d_world_release_particles(world, particle_chunks);
        if (copy_chunks > 0) { sr_3d_world_pool_shrink(&world->copies, world->allocator, (uint32_t)copy_chunks); }
        sr_3d_world_pool_shrink(&world->animators, world->allocator, (uint32_t)animator_chunks);
        return SR_3D_WORLD_NODE_NONE;
    }
    sr_3d_world_init_node(world, group, SR_3D_NODE_KIND_GROUP, NULL);
    for (uint32_t i = 1; i < nodes_count; ++i)
    {
        const sr_3d_node_t* from = &prefab->nodes[i];
        sr_3d_world_node_t* node = sr_3d_world_at(world, group + i);
        sr_3d_world_init_node(world, group + i, from->kind, sr_3d_prefab_object(prefab, from));
        // Without its flag a bone or an animation isn't read, so one that is set has lost its flag.
        assert((from->flags & SR_3D_NODE_ON_BONE) != 0 ? from->bone != SR_3D_WORLD_NODE_NO_BONE : from->bone == 0);
        assert((from->flags & SR_3D_NODE_SKIN_POSED_BY_ANIMATION) != 0
            ? from->animation < prefab->animations_count && from->kind == SR_3D_NODE_KIND_MESH && prefab->meshes[from->object]->skin != NULL : from->animation == 0);
        // A rotation or a scale of all 0 leaves the identity's.
        const sr_3d_quaternion_t* rotation = &from->placement.rotation;
        const sr_fixed_t* scale = from->placement.scale;
        memcpy(node->placement.position, from->placement.position, sizeof(node->placement.position));
        if ((rotation->x | rotation->y | rotation->z | rotation->w) != 0) { node->placement.rotation = *rotation; }
        if ((scale[0] | scale[1] | scale[2]) != 0) { memcpy(node->placement.scale, scale, sizeof(node->placement.scale)); }
        node->id = from->id;
        node->scope = sr_3d_node_scope(from->scope);
        node->frame = from->frame;
        node->fade = from->fade;
        node->visible = (from->flags & SR_3D_NODE_HIDDEN) == 0;
        node->pickable = (from->flags & SR_3D_NODE_UNPICKABLE) == 0;
    }
    // Each is linked first among its siblings, so the last goes first to keep the prefab's order.
    for (uint32_t i = nodes_count; --i > 0;)
    {
        const sr_3d_node_t* from = &prefab->nodes[i];
        assert(from->parent < i);
        const uint32_t bone = (from->flags & SR_3D_NODE_ON_BONE) != 0 ? from->bone : SR_3D_WORLD_NODE_NO_BONE;
        sr_3d_world_link(world, sr_3d_world_handle(world, group + i), sr_3d_world_handle(world, group + from->parent), bone);
    }
    // Before the animators, which write into them.
    if (prefab != NULL && prefab->particles_count != 0) { sr_3d_world_settle_particles(world, group); }
    if (animators_count != 0) { sr_3d_world_start_animators(world, prefab, group); }
    return sr_3d_world_handle(world, group);
}

sr_3d_world_node_handle_t sr_3d_world_instantiate(sr_3d_world_t* world, const sr_3d_prefab_t* prefab, sr_3d_world_node_handle_t parent)
{
    assert(prefab != NULL && sr_3d_world_node(world, parent) != NULL);
    const sr_3d_world_node_handle_t instance = sr_3d_world_make_instance(world, prefab);
    if (instance != SR_3D_WORLD_NODE_NONE) { sr_3d_world_link(world, instance, parent, SR_3D_WORLD_NODE_NO_BONE); }
    return instance;
}

sr_3d_world_node_handle_t sr_3d_world_node_add(sr_3d_world_t* world, uint32_t kind, const void* object, sr_3d_world_node_handle_t parent)
{
    assert(sr_3d_world_node(world, parent) != NULL);
    const uint32_t particle_chunks = world->particles.chunks_count;
    const bool reserved = kind != SR_3D_NODE_KIND_PARTICLES || sr_3d_world_claim_particles(world, (const sr_3d_node_particles_t*)object, 0);
    const uint32_t index = reserved ? sr_3d_world_take_run(world, 1) : SR_3D_WORLD_NO_RUN;
    if (index == SR_3D_WORLD_NO_RUN)
    {
        sr_3d_world_release_particles(world, particle_chunks);
        return SR_3D_WORLD_NODE_NONE;
    }
    sr_3d_world_init_node(world, index, kind, object);
    if (kind == SR_3D_NODE_KIND_PARTICLES) { sr_3d_world_settle_particles(world, index); }
    const sr_3d_world_node_handle_t node = sr_3d_world_handle(world, index);
    sr_3d_world_link(world, node, parent, SR_3D_WORLD_NODE_NO_BONE);
    return node;
}

void sr_3d_world_node_remove(sr_3d_world_t* world, sr_3d_world_node_handle_t node)
{
    assert(node != world->root);
    sr_3d_world_unlink(world, node);
    // Children before their parents, without a stack: down to a node with no children, which ends,
    // then its next sibling, or its parent once it has none left.
    sr_3d_world_node_handle_t at = node;
    while (true)
    {
        const sr_3d_world_node_t* ending = sr_3d_world_live_node(world, at);
        if (ending->first_child != SR_3D_WORLD_NODE_NONE)
        {
            at = ending->first_child;
            continue;
        }
        const sr_3d_world_node_handle_t parent = ending->parent;
        const sr_3d_world_node_handle_t next = ending->next_sibling;
        sr_3d_world_end_node(world, at & 0xffff);
        if (at == node) { return; }
        sr_3d_world_live_node(world, parent)->first_child = next;
        at = parent;
    }
}

uint32_t sr_3d_prefab_node_find(const sr_3d_prefab_t* prefab, uint32_t id)
{
    assert(prefab != NULL);
    if (id == 0) { return 0; }
    for (uint32_t i = 1; i < prefab->nodes_count; ++i)
    {
        if (prefab->nodes[i].id == id) { return i; }
    }
    return 0;
}

sr_3d_world_node_handle_t sr_3d_world_instance_node(const sr_3d_world_t* world, sr_3d_world_node_handle_t instance, uint32_t index)
{
    const sr_3d_world_node_t* group = sr_3d_world_live_node(world, instance);
    if (index == 0) { return SR_3D_WORLD_NODE_NONE; }
    assert(group->run == (instance & 0xffff) && index < group->run_count);
    SR_UNUSED(group);
    if (sr_3d_world_run_node(world, instance, index) == NULL) { return SR_3D_WORLD_NODE_NONE; }
    return sr_3d_world_handle(world, (instance & 0xffff) + index);
}

sr_3d_world_node_handle_t sr_3d_world_node_find(const sr_3d_world_t* world, sr_3d_world_node_handle_t instance, uint32_t id)
{
    const sr_3d_world_node_t* group = sr_3d_world_live_node(world, instance);
    assert(group->run == (instance & 0xffff));
    if (id == 0) { return SR_3D_WORLD_NODE_NONE; }
    for (uint32_t i = 1; i < group->run_count; ++i)
    {
        const sr_3d_world_node_t* node = sr_3d_world_run_node(world, instance, i);
        if (node != NULL && node->id == id) { return sr_3d_world_instance_node(world, instance, i); }
    }
    return SR_3D_WORLD_NODE_NONE;
}

sr_3d_world_node_handle_t sr_3d_world_node_next(const sr_3d_world_t* world, sr_3d_world_node_handle_t within, sr_3d_world_node_handle_t node, bool skip_children)
{
    const sr_3d_world_node_t* at = sr_3d_world_live_node(world, node);
    if (!skip_children && at->first_child != SR_3D_WORLD_NODE_NONE) { return at->first_child; }
    while (node != within)
    {
        if (at->next_sibling != SR_3D_WORLD_NODE_NONE) { return at->next_sibling; }
        node = at->parent;
        at = sr_3d_world_live_node(world, node);    // Fails above the root: node wasn't in within.
    }
    return SR_3D_WORLD_NODE_NONE;
}

// Works out a node's world transform from its parent's, which is NULL for the world's root alone.
// transform can be parent's.
static void sr_3d_world_place(const sr_3d_world_t* world, const sr_3d_world_node_t* node, const sr_3d_transform_t* parent, sr_3d_transform_t* transform)
{
    const sr_3d_placement_t* placement = &node->placement;
    if (parent == NULL)
    {
        sr_3d_transform_from_placement(transform, placement);
        return;
    }
    sr_3d_transform_t posed;
    if (node->bone != SR_3D_WORLD_NODE_NO_BONE)
    {
        const sr_3d_world_node_t* above = sr_3d_world_live_node(world, node->parent);
        sr_3d_skin_bone_transform((const sr_3d_mesh_t*)above->object, &above->pose, node->bone, &posed);
        sr_3d_transform_multiply(&posed, parent, &posed);
        parent = &posed;
    }
    // Many nodes are only moved, which needs none of the products of a rotation and a scale and
    // rounds the same.
    const sr_3d_quaternion_t* q = &placement->rotation;
    const sr_fixed_t* scale = placement->scale;
    if ((q->x | q->y | q->z | (q->w ^ SR_3D_QUATERNION_ONE) | (scale[0] ^ SR_FIXED_1) | (scale[1] ^ SR_FIXED_1) | (scale[2] ^ SR_FIXED_1)) == 0)
    {
        *transform = *parent;
        sr_3d_transform_translate(transform, placement->position[0], placement->position[1], placement->position[2]);
        return;
    }
    sr_3d_transform_t placed;
    sr_3d_transform_from_placement(&placed, placement);
    sr_3d_transform_multiply(transform, parent, &placed);
}

void sr_3d_world_node_transform(const sr_3d_world_t* world, sr_3d_world_node_handle_t node, sr_3d_transform_t* transform)
{
    assert(transform != NULL);
    // From the root down, as sr_3d_world_place_nodes() multiplies, so that both round alike. Each
    // step climbs from the node again to find the next one down, which needs no stack: trees are
    // shallow, and a step up costs far less than a multiply.
    sr_3d_world_node_handle_t placed = SR_3D_WORLD_NODE_NONE;
    while (placed != node)
    {
        sr_3d_world_node_handle_t next = node;
        const sr_3d_world_node_t* at = sr_3d_world_live_node(world, next);
        while (at->parent != placed)
        {
            next = at->parent;
            at = sr_3d_world_live_node(world, next);
        }
        sr_3d_world_place(world, at, placed != SR_3D_WORLD_NODE_NONE ? transform : NULL, transform);
        placed = next;
    }
}

static uint64_t sr_3d_world_magnitude(int64_t value)
{
    return value < 0 ? 0u - (uint64_t)value : (uint64_t)value;
}

// Inverts a transform's linear part, and gives no translation: its cofactors, transposed, over its
// determinant. False if there is no inverse, as when a scale has rounded to nothing.
static bool sr_3d_world_invert(sr_3d_transform_t* inverse, const sr_3d_transform_t* transform)
{
    const sr_fixed_t (*m)[3] = transform->m;
    int64_t cofactors[3][3];    // Twice SR_FIXED_SHIFT fraction bits.
    uint64_t bits = 0;
    for (uint32_t i = 0; i < 3; ++i)
    {
        // Taking the other rows and columns in cyclic order gives each its sign.
        const uint32_t i1 = (i + 1) % 3, i2 = (i + 2) % 3;
        for (uint32_t j = 0; j < 3; ++j)
        {
            const uint32_t j1 = (j + 1) % 3, j2 = (j + 2) % 3;
            cofactors[i][j] = (int64_t)m[i1][j1] * m[i2][j2] - (int64_t)m[i1][j2] * m[i2][j1];
            bits |= sr_3d_world_magnitude(cofactors[i][j]);
        }
    }
    if (bits == 0) { return false; }
    // Each quotient is (cofactor * 2^(2 * SR_FIXED_SHIFT)) / determinant, whose fraction bits are
    // three times SR_FIXED_SHIFT. What of that shift doesn't fit comes off the determinant, so that
    // a small scale keeps its precision and a large one fits.
    const int32_t room = (int32_t)SR_CLZ64(bits) - 2;
    const int32_t up = room < 2 * SR_FIXED_SHIFT ? (room > 0 ? room : 0) : 2 * SR_FIXED_SHIFT;
    const int64_t determinant = (m[0][0] * cofactors[0][0] + m[0][1] * cofactors[0][1] + m[0][2] * cofactors[0][2]) >> (2 * SR_FIXED_SHIFT - up);
    const uint64_t divisor = sr_3d_world_magnitude(determinant);
    if (divisor == 0) { return false; }
    sr_3d_transform_identity(inverse);
    for (uint32_t i = 0; i < 3; ++i)
    {
        for (uint32_t j = 0; j < 3; ++j)
        {
            const int64_t entry = (int64_t)(((sr_3d_world_magnitude(cofactors[j][i]) << up) + divisor / 2) / divisor);
            inverse->m[i][j] = (sr_fixed_t)((cofactors[j][i] < 0) != (determinant < 0) ? -entry : entry);
        }
    }
    return true;
}

// a x b for unit vectors in 2.30, brought to unit length. False if they are parallel.
static bool sr_3d_world_cross(int32_t* result, const int32_t* a, const int32_t* b)
{
    sr_3d_quaternion_t q;
    q.x = (int32_t)(((int64_t)a[1] * b[2] - (int64_t)a[2] * b[1]) >> SR_3D_QUATERNION_SHIFT);
    q.y = (int32_t)(((int64_t)a[2] * b[0] - (int64_t)a[0] * b[2]) >> SR_3D_QUATERNION_SHIFT);
    q.z = (int32_t)(((int64_t)a[0] * b[1] - (int64_t)a[1] * b[0]) >> SR_3D_QUATERNION_SHIFT);
    q.w = 0;
    if ((q.x | q.y | q.z) == 0) { return false; }
    sr_3d_quaternion_normalize(&q);
    result[0] = q.x; result[1] = q.y; result[2] = q.z;
    return true;
}

// The rotation that takes x, y and z to these unit axes in 2.30, at right angles and right-handed.
static void sr_3d_world_rotation_from_axes(sr_3d_quaternion_t* rotation, const int32_t (*axes)[3])
{
    // Each member times four of the largest, in quarters so that they fit. Normalising divides
    // the largest out.
    const int32_t quarter = SR_3D_QUATERNION_ONE / 4;
    const int32_t xx = axes[0][0] / 4, yy = axes[1][1] / 4, zz = axes[2][2] / 4;
    int32_t q[4];
    if (xx + yy + zz >= 0)
    {
        q[0] = axes[1][2] / 4 - axes[2][1] / 4;
        q[1] = axes[2][0] / 4 - axes[0][2] / 4;
        q[2] = axes[0][1] / 4 - axes[1][0] / 4;
        q[3] = quarter + xx + yy + zz;
    }
    else
    {
        const uint32_t i = xx >= yy && xx >= zz ? 0 : yy >= zz ? 1 : 2;
        const uint32_t j = (i + 1) % 3, k = (i + 2) % 3;
        q[i] = quarter + axes[i][i] / 4 - axes[j][j] / 4 - axes[k][k] / 4;
        q[j] = axes[i][j] / 4 + axes[j][i] / 4;
        q[k] = axes[i][k] / 4 + axes[k][i] / 4;
        q[3] = axes[j][k] / 4 - axes[k][j] / 4;
    }
    *rotation = (sr_3d_quaternion_t) { q[0], q[1], q[2], q[3] };
    sr_3d_quaternion_normalize(rotation);
}

// Changes a placement in one transform's space to the same place in another's. One whose scale has
// rounded to nothing has no inverse, and leaves it as it was.
static void sr_3d_world_place_between(sr_3d_placement_t* placement, const sr_3d_transform_t* from, const sr_3d_transform_t* to)
{
    sr_3d_transform_t inverse;
    if (!sr_3d_world_invert(&inverse, to)) { return; }

    // The position, then twice what it is still out by, as the inverse's entries are rounded.
    sr_fixed_t position[3], reached[3];
    sr_3d_transform_point(position, from, placement->position);
    memset(placement->position, 0, sizeof(placement->position));
    for (uint32_t pass = 0; pass < 3; ++pass)
    {
        sr_3d_transform_point(reached, to, placement->position);
        for (uint32_t i = 0; i < 3; ++i) { reached[i] = position[i] - reached[i]; }
        sr_3d_transform_direction(reached, &inverse, reached);
        for (uint32_t i = 0; i < 3; ++i) { placement->position[i] += reached[i]; }
    }

    // Where its own axes go, the columns, without its scale: a thin node's keep their precision.
    // Their lengths are what its scale changes by.
    sr_3d_transform_t turned = *from;
    memset(turned.t, 0, sizeof(turned.t));
    sr_3d_transform_multiply(&turned, &inverse, &turned);
    sr_3d_transform_rotate(&turned, &placement->rotation);
    int32_t axes[3][3];
    for (uint32_t i = 0; i < 2; ++i)
    {
        sr_3d_quaternion_t axis = { turned.m[0][i], turned.m[1][i], turned.m[2][i], 0 };
        sr_3d_quaternion_normalize(&axis);
        axes[i][0] = axis.x; axes[i][1] = axis.y; axes[i][2] = axis.z;
    }
    // The nearest right angles that keep x. Any shear is lost here. A mirror shows as a z that
    // points the other way, which its scale takes.
    if (!sr_3d_world_cross(axes[2], axes[0], axes[1]))
    {
        // Squashed flat by what it was under: it stays too small to see rather than show again.
        for (uint32_t i = 0; i < 3; ++i) { placement->scale[i] = 1; }
        return;
    }
    sr_3d_world_cross(axes[1], axes[2], axes[0]);
    sr_3d_world_rotation_from_axes(&placement->rotation, (const int32_t (*)[3])axes);
    for (uint32_t i = 0; i < 3; ++i)
    {
        const int64_t length = ((int64_t)turned.m[0][i] * axes[i][0] + (int64_t)turned.m[1][i] * axes[i][1] + (int64_t)turned.m[2][i] * axes[i][2]) >> SR_3D_QUATERNION_SHIFT;
        const sr_fixed_t scale = (sr_fixed_t)((placement->scale[i] * length + SR_FIXED_1 / 2) >> SR_FIXED_SHIFT);
        placement->scale[i] = scale != 0 ? scale : 1;   // None can be 0.
    }
}

// The space that a child of a node is placed in: the node's, or one of its bones'.
static void sr_3d_world_space_under(const sr_3d_world_t* world, sr_3d_world_node_handle_t parent, uint32_t bone, sr_3d_transform_t* transform)
{
    sr_3d_world_node_transform(world, parent, transform);
    if (bone == SR_3D_WORLD_NODE_NO_BONE) { return; }
    const sr_3d_world_node_t* above = sr_3d_world_live_node(world, parent);
    sr_3d_transform_t posed;
    sr_3d_skin_bone_transform((const sr_3d_mesh_t*)above->object, &above->pose, bone, &posed);
    sr_3d_transform_multiply(transform, transform, &posed);
}

static void sr_3d_world_move_node(sr_3d_world_t* world, sr_3d_world_node_handle_t node, sr_3d_world_node_handle_t parent, uint32_t bone, bool in_place)
{
    assert(node != world->root);
    for (sr_3d_world_node_handle_t above = parent; above != SR_3D_WORLD_NODE_NONE; above = sr_3d_world_live_node(world, above)->parent) { assert(above != node); }
    sr_3d_world_node_t* moving = sr_3d_world_live_node(world, node);
    if (in_place && (moving->parent != parent || moving->bone != bone))
    {
        sr_3d_transform_t from, to;
        sr_3d_world_space_under(world, moving->parent, moving->bone, &from);
        sr_3d_world_space_under(world, parent, bone, &to);
        // Two alike, such as a group at the identity and what it is under, change nothing.
        if (memcmp(&from, &to, sizeof(from)) != 0) { sr_3d_world_place_between(&moving->placement, &from, &to); }
    }
    sr_3d_world_unlink(world, node);
    sr_3d_world_link(world, node, parent, bone);
}

void sr_3d_world_node_reparent_with_args(sr_3d_world_t* world, sr_3d_world_node_handle_t node, sr_3d_world_node_reparent_args_t args)
{
    sr_3d_world_move_node(world, node, args.parent, SR_3D_WORLD_NODE_NO_BONE, args.in_place);
}

void sr_3d_world_node_reparent_to_bone_with_args(sr_3d_world_t* world, sr_3d_world_node_handle_t node, sr_3d_world_node_handle_t parent, sr_3d_world_node_reparent_to_bone_args_t args)
{
    assert(args.bone != SR_3D_WORLD_NODE_NO_BONE);
    sr_3d_world_move_node(world, node, parent, args.bone, args.in_place);
}

// Moves every particle node's system on, once the animations have placed the nodes. A hidden one is
// emptied, and starts again when it is shown.
static void sr_3d_world_advance_particles(sr_3d_world_t* world, sr_fixed_t seconds)
{
    const uint32_t particles_count = world->particles.chunks_count * SR_3D_WORLD_CHUNK_PARTICLES;
    for (uint32_t i = 0; i < particles_count; ++i)
    {
        sr_3d_world_particles_t* particles = sr_3d_world_particles_at(world, i);
        if (particles->state != SR_3D_WORLD_PARTICLES_LIVE) { continue; }
        sr_3d_particles_t* system = particles->system;
        const sr_3d_world_node_t* node = sr_3d_world_at(world, particles->node);
        while (node->visible && node->parent != SR_3D_WORLD_NODE_NONE) { node = sr_3d_world_at(world, node->parent & 0xffff); }
        if (!node->visible)
        {
            system->count = 0;
            system->births = 0;
            particles->started = false;
            continue;
        }
        sr_3d_world_node_transform(world, sr_3d_world_handle(world, particles->node), &system->transform);
        sr_3d_particles_advance(system, seconds);
        if (!particles->started)
        {
            particles->started = true;
            sr_3d_particles_burst(system, particles->burst);
        }
    }
}

sr_3d_particles_t* sr_3d_world_node_particles(const sr_3d_world_t* world, sr_3d_world_node_handle_t node)
{
    const sr_3d_world_node_t* live = sr_3d_world_live_node(world, node);
    assert(live->kind == SR_3D_NODE_KIND_PARTICLES);
    return (sr_3d_particles_t*)live->object;
}

void sr_3d_world_node_burst(sr_3d_world_t* world, sr_3d_world_node_handle_t node, uint32_t count)
{
    sr_3d_particles_t* system = sr_3d_world_node_particles(world, node);
    sr_3d_world_node_transform(world, node, &system->transform);
    sr_3d_particles_burst(system, count);
}

void sr_3d_world_advance(sr_3d_world_t* world, sr_fixed_t seconds)
{
    assert(world != NULL);
    SR_PROBE_BEGIN(world_advance);
    const uint32_t animators_count = world->animators.chunks_count * SR_3D_WORLD_CHUNK_ANIMATORS;
    for (uint32_t i = 0; i < animators_count; ++i)
    {
        sr_3d_world_animator_t* animator = sr_3d_world_animator_at(world, i);
        if (animator->animation == NULL || animator->group == SR_3D_WORLD_NO_RUN) { continue; }
        sr_3d_animator_advance(&animator->animator, seconds);
        sr_3d_world_write_animator(world, animator);
    }
    sr_3d_world_advance_particles(world, seconds);
    SR_PROBE_END(world_advance);
}

void sr_3d_world_node_play(sr_3d_world_t* world, sr_3d_world_node_handle_t node, uint32_t clip, sr_fixed_t blend_seconds, uint32_t flags)
{
    sr_3d_world_animator_t* animator = sr_3d_world_live_node(world, node)->animator;
    assert(animator != NULL);
    // A skin's key frames are its own, so it holds the one that it is nearest itself.
    for (uint32_t i = animator->first_posed_skin; i != SR_3D_WORLD_NO_RUN;)
    {
        sr_3d_world_node_t* posed = sr_3d_world_at(world, i);
        if (posed->run != SR_3D_WORLD_NO_RUN)
        {
            sr_3d_animator_t own = sr_3d_world_posed_skin_animator(animator, posed);
            sr_3d_animator_play(&own, clip, blend_seconds, flags);
            posed->held_frame = own.blend_frame;
        }
        i = posed->next_posed_skin;
    }
    // So does each animation after the first.
    for (sr_3d_world_animator_t* follower = animator->next; follower != NULL; follower = follower->next)
    {
        sr_3d_animator_t own = sr_3d_world_following_animator(animator, follower);
        sr_3d_animator_play(&own, clip, blend_seconds, flags);
        follower->animator.blend_frame = own.blend_frame;
        follower->animator.stepped_frame = own.stepped_frame;
    }
    sr_3d_animator_play(&animator->animator, clip, blend_seconds, flags);
    sr_3d_world_write_animator(world, animator);
}

sr_3d_animator_t* sr_3d_world_node_animator(const sr_3d_world_t* world, sr_3d_world_node_handle_t node)
{
    sr_3d_world_animator_t* animator = sr_3d_world_live_node(world, node)->animator;
    return animator != NULL ? &animator->animator : NULL;
}

sr_3d_material_t* sr_3d_world_node_unshare_material(sr_3d_world_t* world, sr_3d_world_node_handle_t node, uint32_t submesh)
{
    sr_3d_world_node_t* live = sr_3d_world_live_node(world, node);
    sr_3d_material_t* own = sr_3d_world_find_material(world, live, submesh);
    if (own != NULL) { return own; }
    if (sr_3d_world_reserve_copies(world, 1) < 0) { return NULL; }
    sr_3d_world_make_copy(world, live, submesh, 0);
    return sr_3d_world_find_material(world, live, submesh);
}

// A light or camera node's own copy of what it holds, made if it has none, or NULL if it can't be.
static sr_3d_world_copy_t* sr_3d_world_unshare_object(sr_3d_world_t* world, sr_3d_world_node_t* node)
{
    if (node->first_copy == SR_3D_WORLD_NO_RUN)
    {
        if (sr_3d_world_reserve_copies(world, 1) < 0) { return NULL; }
        sr_3d_world_make_copy(world, node, 0, 0);
    }
    return sr_3d_world_copy_at(world, node->first_copy);
}

sr_3d_node_light_t* sr_3d_world_node_unshare_light(sr_3d_world_t* world, sr_3d_world_node_handle_t node)
{
    sr_3d_world_node_t* live = sr_3d_world_live_node(world, node);
    assert(live->kind == SR_3D_NODE_KIND_LIGHT);
    sr_3d_world_copy_t* own = sr_3d_world_unshare_object(world, live);
    return own != NULL ? &own->held.light : NULL;
}

sr_3d_node_camera_t* sr_3d_world_node_unshare_camera(sr_3d_world_t* world, sr_3d_world_node_handle_t node)
{
    sr_3d_world_node_t* live = sr_3d_world_live_node(world, node);
    assert(live->kind == SR_3D_NODE_KIND_CAMERA);
    sr_3d_world_copy_t* own = sr_3d_world_unshare_object(world, live);
    return own != NULL ? &own->held.camera : NULL;
}

sr_3d_material_t* sr_3d_world_node_material(const sr_3d_world_t* world, sr_3d_world_node_handle_t node, uint32_t submesh)
{
    const sr_3d_world_node_t* live = sr_3d_world_live_node(world, node);
    assert(live->kind == SR_3D_NODE_KIND_MESH && submesh < ((const sr_3d_mesh_t*)live->object)->submeshes_count);
    return sr_3d_world_find_material(world, live, submesh);
}

// Whether two placements are the same, value for value.
static bool sr_3d_world_same_placement(const sr_3d_placement_t* a, const sr_3d_placement_t* b)
{
    int32_t differs = (a->position[0] ^ b->position[0]) | (a->position[1] ^ b->position[1]) | (a->position[2] ^ b->position[2]);
    differs |= (a->rotation.x ^ b->rotation.x) | (a->rotation.y ^ b->rotation.y) | (a->rotation.z ^ b->rotation.z) | (a->rotation.w ^ b->rotation.w);
    differs |= (a->scale[0] ^ b->scale[0]) | (a->scale[1] ^ b->scale[1]) | (a->scale[2] ^ b->scale[2]);
    return differs == 0;
}

// Sets every node's world transform and drawn_alpha, parents first. A hidden node's is 0, and
// so its subtree's are, but a pick may want where they are. It skips the subtrees of nodes that are
// neither visible nor pickable.
// A transform is kept while what it was made from is the same: the node's placement and its
// parent's transform. Comparing rather than marking what changes sees what a game writes into its
// nodes. A node on a bone is always placed, as the pose that moves it is its parent's.
static void sr_3d_world_place_nodes(sr_3d_world_t* world)
{
    // The walk of sr_3d_world_node_next(), keeping the parent at hand. Links name live nodes, so
    // their indices will do.
    sr_3d_world_node_t* node = sr_3d_world_live_node(world, world->root);
    sr_3d_world_node_t* parent = NULL;
    while (true)
    {
        node->placed = node->visible || node->pickable;
        if (node->placed)
        {
            node->moved = (parent != NULL && parent->moved) || node->bone != SR_3D_WORLD_NODE_NO_BONE || !sr_3d_world_same_placement(&node->placement, &node->placed_from);
            if (node->moved)
            {
                sr_3d_world_place(world, node, parent != NULL ? &parent->world : NULL, &node->world);
                node->placed_from = node->placement;
            }
            const uint32_t alpha = node->visible ? 255u - node->fade : 0;
            node->drawn_alpha = (uint8_t)(parent != NULL ? (alpha * parent->drawn_alpha + 127) / 255 : alpha);
            if (node->first_child != SR_3D_WORLD_NODE_NONE)
            {
                parent = node;
                node = sr_3d_world_at(world, node->first_child & 0xffff);
                continue;
            }
        }
        else
        {
            // What is above it can move while it is skipped.
            node->placed_from.scale[0] = 0;
        }
        while (parent != NULL && node->next_sibling == SR_3D_WORLD_NODE_NONE)
        {
            node = parent;
            parent = node->parent != SR_3D_WORLD_NODE_NONE ? sr_3d_world_at(world, node->parent & 0xffff) : NULL;
        }
        if (parent == NULL) { return; }
        node = sr_3d_world_at(world, node->next_sibling & 0xffff);
    }
}

// The length of a vector whose parts are each at most 2^30 either way.
static sr_fixed_t sr_3d_world_length(sr_fixed_t x, sr_fixed_t y, sr_fixed_t z)
{
    const uint64_t squared = (uint64_t)((int64_t)x * x) + (uint64_t)((int64_t)y * y) + (uint64_t)((int64_t)z * z);
    // The root of its top 32 bits, a bit at a time.
    uint32_t shift = 0;
    while ((squared >> (2 * shift)) > UINT32_MAX) { ++shift; }
    uint32_t left = (uint32_t)(squared >> (2 * shift));
    uint32_t root = 0;
    for (uint32_t bit = 1u << 30; bit != 0; bit >>= 2)
    {
        const uint32_t step = root + bit;
        root >>= 1;
        if (left >= step)
        {
            left -= step;
            root += bit;
        }
    }
    return (sr_fixed_t)(root << shift);
}

// The brightest channel of a light, whichever its sign (M3G has negative ones), under 128.
static sr_fixed_t sr_3d_world_light_peak(const sr_3d_node_light_t* light)
{
    const sr_fixed_t channels[3] = { light->color.r, light->color.g, light->color.b };
    sr_fixed_t peak = 0;
    for (uint32_t i = 0; i < 3; ++i)
    {
        const sr_fixed_t limit = SR_INT32_TO_FIXED(128) - 1;
        const sr_fixed_t channel = channels[i] > limit || channels[i] < -limit ? limit : channels[i] < 0 ? -channels[i] : channels[i];
        if (channel > peak) { peak = channel; }
    }
    return peak;
}

// A light's brightest channel at a distance from it, by its attenuation alone: under 2^31.
static sr_fixed_t sr_3d_world_light_at(const sr_3d_node_light_t* light, sr_fixed_t peak, sr_fixed_t distance)
{
    const sr_fixed_t* attenuation = light->attenuation;
    if ((attenuation[0] | attenuation[1] | attenuation[2]) == 0) { return peak; }
    const int64_t slope = attenuation[1] + (((int64_t)attenuation[2] * distance) >> SR_FIXED_SHIFT);
    if (slope > INT32_MAX) { return 0; }
    const int64_t divisor = attenuation[0] + ((slope * distance) >> SR_FIXED_SHIFT);
    const int64_t scaled = (int64_t)peak << SR_FIXED_SHIFT;
    if (divisor > scaled) { return 0; }
    const int64_t strength = divisor < 1 ? scaled : scaled / divisor;
    return strength > INT32_MAX ? INT32_MAX : (sr_fixed_t)strength;
}

// Whether an omni or spot light reaches a sphere, and how strong it is there, to rank it by, which
// must change smoothly as either moves. So it isn't taken at the sphere's nearest point, as all the
// lights inside a large sphere would tie, but at d * d / (d + radius) from the light: no nearer than
// that point, and nearer as the light nears the centre. A spot light's falls to 0 as the sphere
// leaves its cone, and ignores its exponent.
static bool sr_3d_world_light_reaches(const sr_3d_world_node_t* node, const sr_fixed_t* center, sr_fixed_t radius, sr_fixed_t* strength)
{
    const sr_3d_node_light_t* light = (const sr_3d_node_light_t*)node->object;
    const sr_fixed_t peak = sr_3d_world_light_peak(light);
    if (peak == 0) { return false; }
    sr_fixed_t from[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        // Further than this, sr_3d.h's lights reach nothing either.
        const int64_t difference = (int64_t)center[i] - node->world.t[i];
        if (difference > ((int64_t)1 << 30) || difference < -((int64_t)1 << 30)) { return false; }
        from[i] = (sr_fixed_t)difference;
    }
    const sr_fixed_t distance = sr_3d_world_length(from[0], from[1], from[2]);
    // Under this it lights nothing by a whole step of 255.
    if (sr_3d_world_light_at(light, peak, distance > radius ? distance - radius : 0) < SR_FIXED_1 / 256) { return false; }

    const int64_t span = (int64_t)distance + radius;
    *strength = sr_3d_world_light_at(light, peak, span == 0 ? 0 : (sr_fixed_t)((int64_t)distance * distance / span));
    if (light->type != SR_3D_NODE_LIGHT_SPOT) { return true; }

    // How far the centre is outside the cone: from its position along the axis and away from it.
    const sr_fixed_t (*m)[3] = node->world.m;
    const sr_fixed_t scale = sr_3d_world_length(m[0][2], m[1][2], m[2][2]);
    if (scale == 0) { return true; }
    const int64_t along = -((int64_t)from[0] * m[0][2] + (int64_t)from[1] * m[1][2] + (int64_t)from[2] * m[2][2]) / scale;
    const sr_fixed_t across[3] = {
        (sr_fixed_t)(from[0] + along * m[0][2] / scale),
        (sr_fixed_t)(from[1] + along * m[1][2] / scale),
        (sr_fixed_t)(from[2] + along * m[2][2] / scale),
    };
    const sr_fixed_t away = sr_3d_world_length(across[0], across[1], across[2]);
    sr_fixed_t sina, cosa;
    sr_maths_trig(light->spot_angle < 0 ? 0 : light->spot_angle > SR_INT32_TO_FIXED(90) ? SR_INT32_TO_FIXED(90) : light->spot_angle, &sina, &cosa);
    const int64_t outside = ((int64_t)away * cosa - along * sina) >> SR_FIXED_SHIFT;
    if (outside > radius) { return false; }
    if (outside > 0) { *strength = (sr_fixed_t)(*strength * (radius - outside) / radius); }
    return true;
}

// Whether a light lights a scope in the last draw: visible, with every ancestor so too, and placed.
static bool sr_3d_world_light_shines(const sr_3d_world_t* world, const sr_3d_world_node_t* node, uint32_t scope)
{
    const uint32_t own = sr_3d_node_scope(((const sr_3d_node_light_t*)node->object)->scope);
    if ((own & scope) == 0 || (own & world->drawn_scope) == 0 || !node->placed) { return false; }
    const sr_3d_world_node_t* above = node;
    while (above->visible && above->parent != SR_3D_WORLD_NODE_NONE) { above = sr_3d_world_live_node(world, above->parent); }
    return above->visible;
}

static void sr_3d_world_set_light(sr_3d_light_t* light, const sr_3d_world_node_t* node)
{
    const sr_3d_node_light_t* held = (const sr_3d_node_light_t*)node->object;
    light->transform = node->world;
    light->color = held->color;
    memcpy(light->attenuation, held->attenuation, sizeof(light->attenuation));
    light->spot_angle = held->spot_angle;
    light->spot_exponent = held->spot_exponent;
    light->type = held->type == SR_3D_NODE_LIGHT_OMNI ? SR_3D_LIGHT_OMNI : held->type == SR_3D_NODE_LIGHT_SPOT ? SR_3D_LIGHT_SPOT : SR_3D_LIGHT_DIRECTIONAL;
}

// sr_3d_world_lighting(). Returns whether the lights depend on the sphere: not if no omni or spot
// light could be among them.
static bool sr_3d_world_light_sphere(const sr_3d_world_t* world, const sr_fixed_t* center, sr_fixed_t radius, uint32_t scope, sr_3d_lighting_t* lighting)
{
    memset(lighting, 0, sizeof(*lighting));
    int64_t ambient[3] = { 0, 0, 0 };
    uint32_t count = 0;
    bool placed = false;
    const sr_3d_world_node_t* node;
    for (uint32_t i = world->first_light; i != SR_3D_WORLD_NO_RUN; i = node->next_drawn)
    {
        node = sr_3d_world_at(world, i);
        const sr_3d_node_light_t* light = (const sr_3d_node_light_t*)node->object;
        if (!sr_3d_world_light_shines(world, node, scope)) { continue; }
        if (light->type == SR_3D_NODE_LIGHT_AMBIENT)
        {
            ambient[0] += light->color.r;
            ambient[1] += light->color.g;
            ambient[2] += light->color.b;
        }
        else if (light->type != SR_3D_NODE_LIGHT_DIRECTIONAL)
        {
            placed = true;
        }
        else if (count < SR_3D_MAX_LIGHTS && sr_3d_world_light_peak(light) != 0)
        {
            sr_3d_world_set_light(&lighting->lights[count++], node);
        }
    }
    const int64_t limit = SR_INT32_TO_FIXED(128) - 1;
    lighting->ambient.r = (sr_fixed_t)(ambient[0] < 0 ? 0 : ambient[0] > limit ? limit : ambient[0]);
    lighting->ambient.g = (sr_fixed_t)(ambient[1] < 0 ? 0 : ambient[1] > limit ? limit : ambient[1]);
    lighting->ambient.b = (sr_fixed_t)(ambient[2] < 0 ? 0 : ambient[2] > limit ? limit : ambient[2]);
    if (!placed || count == SR_3D_MAX_LIGHTS) { return false; }

    // The strongest that there is room for, in index order.
    const sr_3d_world_node_t* chosen[SR_3D_MAX_LIGHTS];
    sr_fixed_t strengths[SR_3D_MAX_LIGHTS];
    const uint32_t room = SR_3D_MAX_LIGHTS - count;
    uint32_t chosen_count = 0;
    sr_fixed_t left_out = 0;
    for (uint32_t i = world->first_light; i != SR_3D_WORLD_NO_RUN; i = node->next_drawn)
    {
        node = sr_3d_world_at(world, i);
        const uint32_t type = ((const sr_3d_node_light_t*)node->object)->type;
        sr_fixed_t strength;
        if ((type != SR_3D_NODE_LIGHT_OMNI && type != SR_3D_NODE_LIGHT_SPOT) || !sr_3d_world_light_shines(world, node, scope)
            || !sr_3d_world_light_reaches(node, center, radius, &strength))
        {
            continue;
        }
        if (chosen_count == room)
        {
            // The weakest makes way, the last of those that tie: this one if it is no stronger.
            uint32_t weakest = 0;
            for (uint32_t k = 1; k < room; ++k) { if (strengths[k] <= strengths[weakest]) { weakest = k; } }
            const sr_fixed_t weaker = strength <= strengths[weakest] ? strength : strengths[weakest];
            if (weaker > left_out) { left_out = weaker; }
            if (strength <= strengths[weakest]) { continue; }
            --chosen_count;
            for (uint32_t k = weakest; k < chosen_count; ++k)
            {
                chosen[k] = chosen[k + 1];
                strengths[k] = strengths[k + 1];
            }
        }
        chosen[chosen_count] = node;
        strengths[chosen_count++] = strength;
    }
    for (uint32_t k = 0; k < chosen_count; ++k)
    {
        sr_3d_light_t* light = &lighting->lights[count++];
        sr_3d_world_set_light(light, chosen[k]);
        if (left_out == 0) { continue; }
        // Black where it ties with the strongest left out, and whole from 4/3 of that one's strength.
        const int64_t share = ((int64_t)(strengths[k] - left_out) * 4 << SR_FIXED_SHIFT) / strengths[k];
        if (share >= SR_FIXED_1) { continue; }
        light->color.r = SR_FIXED_MUL(light->color.r, (sr_fixed_t)share);
        light->color.g = SR_FIXED_MUL(light->color.g, (sr_fixed_t)share);
        light->color.b = SR_FIXED_MUL(light->color.b, (sr_fixed_t)share);
    }
    return true;
}

void sr_3d_world_lighting(const sr_3d_world_t* world, const sr_fixed_t center[3], sr_fixed_t radius, uint32_t scope, sr_3d_lighting_t* lighting)
{
    assert(world != NULL && center != NULL && lighting != NULL);
    assert(radius >= 0);
    sr_3d_world_light_sphere(world, center, radius, scope, lighting);
}

// The sphere around a mesh node's bounding box as the last draw placed it. A mesh with no box has a
// radius of 0.
static sr_fixed_t sr_3d_world_mesh_sphere(const sr_3d_world_node_t* node, sr_fixed_t* center)
{
    const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)node->object;
    sr_3d_transform_point(center, &node->world, mesh->positions_center);
    sr_fixed_t sides[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        const sr_fixed_t scale = sr_3d_world_length(node->world.m[0][i], node->world.m[1][i], node->world.m[2][i]);
        const int64_t side = ((int64_t)mesh->positions_extents[i] * scale) >> SR_FIXED_SHIFT;
        sides[i] = side > (1 << 29) ? 1 << 29 : (sr_fixed_t)side;
    }
    return sr_3d_world_length(sides[0], sides[1], sides[2]);
}

// Sets a camera to the world's camera node, hidden or not, over the whole of a backbuffer, once the
// nodes are placed. Returns its scope.
static uint32_t sr_3d_world_node_camera(const sr_3d_world_t* world, const sr_backbuffer_t* backbuffer, sr_3d_camera_t* camera)
{
    const sr_3d_world_node_t* node = sr_3d_world_live_node(world, world->camera);
    assert(node->kind == SR_3D_NODE_KIND_CAMERA);
    const sr_3d_node_camera_t* held = (const sr_3d_node_camera_t*)node->object;
    const int32_t width = backbuffer->width;
    const int32_t height = backbuffer->height;

    // Its axes without their scale, or the shear of a scale above a rotation: what looks the same
    // way from the same place.
    sr_3d_transform_t placed;
    const sr_3d_world_node_t* above = node;
    while (above->placed && above->parent != SR_3D_WORLD_NODE_NONE) { above = sr_3d_world_live_node(world, above->parent); }
    if (above->placed) { placed = node->world; }
    else { sr_3d_world_node_transform(world, world->camera, &placed); } // In a subtree that isn't placed.
    sr_fixed_t target[3], up[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        target[i] = placed.t[i] - placed.m[i][2];
        up[i] = placed.m[i][1];
    }
    sr_3d_transform_look_at(&camera->transform, placed.t, target, up);
    if (held->type == SR_3D_PROJECTION_ORTHOGRAPHIC)
    {
        sr_3d_orthographic_init(&camera->projection, (sr_fixed_t)((int64_t)held->fovy * width / height), held->fovy, held->near, held->far);
    }
    else
    {
        sr_3d_perspective_init(&camera->projection, held->fovy, SR_FIXED_DIV(width, height), held->near, held->far);
    }
    camera->half_width = SR_INT32_TO_FIXED(width) / 2;
    camera->half_height = SR_INT32_TO_FIXED(height) / 2;
    return sr_3d_node_scope(held->scope);
}

// What is drawn is in parts: one for a sprite or a node's particles, and for a mesh one for each layer and kind, opaque or
// blended, that its submeshes' materials have. A part's rank is its layer and kind as one number,
// in the order they are drawn: 2 or more, as layers start at -63, and odd if it blends.
#define SR_3D_WORLD_RANK(layer, blends) ((uint32_t)((layer) + 64) * 2 + ((blends) ? 1 : 0))

// Gives the next part of what a node holds, by rank: the first whose rank is over after. Returns
// its rank, or 0 if there is none, and sets submeshes to sr_3d_draw_mesh_args_t::submeshes for it:
// 0 if it is the only part, a sprite's or particles' too. Sets unsorted to whether the z-buffer alone doesn't
// settle what shows of the part, so that an opaque one can't be sorted by depth.
static uint32_t sr_3d_world_next_part(const sr_3d_world_t* world, const sr_3d_world_node_t* node, uint32_t after, uint32_t* submeshes, bool* unsorted)
{
    const uint32_t order_shows = SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF | SR_3D_COLOR_WRITE_OFF;
    *submeshes = 0;
    *unsorted = false;
    if (node->kind == SR_3D_NODE_KIND_SPRITE || node->kind == SR_3D_NODE_KIND_PARTICLES)
    {
        const sr_3d_sprite_t* sprite = node->kind == SR_3D_NODE_KIND_SPRITE ? (const sr_3d_sprite_t*)node->object
            : ((const sr_3d_particles_t*)node->object)->emitter.sprite;
        assert(sprite->layer >= -63 && sprite->layer <= 63);
        const bool blends = (sprite->compositing & SR_3D_BLEND_ADD) != 0 || (sprite->sheet->image->type & sr_backbuffer_type_alpha) != 0;
        const uint32_t rank = SR_3D_WORLD_RANK(sprite->layer, blends);
        *unsorted = (sprite->compositing & order_shows) != 0;
        return rank > after ? rank : 0;
    }
    if (node->kind != SR_3D_NODE_KIND_MESH) { return 0; }
    const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)node->object;
    assert(mesh->submeshes_count <= SR_3D_MESH_MAX_SUBMESHES);
    const sr_3d_material_t* materials[SR_3D_MESH_MAX_SUBMESHES];
    const sr_3d_material_t* const* own = sr_3d_world_own_materials(world, node, materials);
    uint32_t next = 0;
    bool whole = true;
    for (uint32_t i = 0; i < mesh->submeshes_count; ++i)
    {
        const sr_3d_material_t* material = mesh->submeshes[i].material;
        if (material == NULL) { continue; }
        if (own != NULL && own[i] != NULL) { material = own[i]; }
        assert(material->layer >= -63 && material->layer <= 63);
        const uint32_t rank = SR_3D_WORLD_RANK(material->layer, sr_3d_material_blends(material));
        if (rank > after && (next == 0 || rank < next))
        {
            whole = whole && next == 0;
            next = rank;
            *submeshes = 0;
            *unsorted = false;
        }
        if (rank == next)
        {
            *submeshes |= 1u << i;
            *unsorted = *unsorted || (material->compositing & order_shows) != 0;
        }
        else { whole = false; }
    }
    // A whole mesh's mask is 0, which sr_3d draws faster than one of every submesh.
    if (whole) { *submeshes = 0; }
    return next;
}

// The rank that a node's next part is drawn at: every part of a node that fades blends.
static uint32_t sr_3d_world_drawn_rank(const sr_3d_world_node_t* node)
{
    return node->drawn_rank | (node->drawn_alpha != 255 ? 1u : 0u);
}

// Whether a node's next part is drawn before another node's, each by its index. No two are equal,
// so one order of them all is right, whatever order they are sorted from.
static bool sr_3d_world_drawn_before(const sr_3d_world_t* world, uint32_t a, uint32_t b)
{
    const sr_3d_world_node_t* node_a = sr_3d_world_at(world, a);
    const sr_3d_world_node_t* node_b = sr_3d_world_at(world, b);
    const uint32_t rank_a = sr_3d_world_drawn_rank(node_a);
    const uint32_t rank_b = sr_3d_world_drawn_rank(node_b);
    if (rank_a != rank_b) { return rank_a < rank_b; }
    // What blends goes from back to front. What is opaque goes from front to back, after what is unsorted.
    const bool blends = (rank_a & 1) != 0;
    if (!blends && node_a->drawn_unsorted != node_b->drawn_unsorted) { return node_a->drawn_unsorted; }
    if ((blends || !node_a->drawn_unsorted) && node_a->drawn_depth != node_b->drawn_depth) { return (node_a->drawn_depth < node_b->drawn_depth) == blends; }
    return a < b;
}

// Links the nodes to draw, once they are placed, in the order of their indices, each at its first
// part. Returns the first's index. The lists here are of indices linked by next_drawn, and an empty
// one is SR_3D_WORLD_NO_RUN. All that is opaque is unsorted without a z-buffer.
static uint32_t sr_3d_world_list_drawn(sr_3d_world_t* world, uint32_t scope, bool has_z_buffer)
{
    const sr_3d_transform_t* camera = &world->drawn_camera.transform;
    uint16_t first = SR_3D_WORLD_NO_RUN;
    uint16_t* link = &first;
    const uint32_t nodes_count = world->nodes.chunks_count * SR_3D_WORLD_CHUNK_NODES;
    for (uint32_t i = 0; i < nodes_count; ++i)
    {
        sr_3d_world_node_t* node = sr_3d_world_at(world, i);
        if (node->drawn_alpha == 0) { continue; }
        // Most nodes are groups, so what isn't drawn is told first by what is already in the cache.
        uint32_t submeshes;
        bool unsorted = false;
        const bool draws = node->kind == SR_3D_NODE_KIND_MESH || node->kind == SR_3D_NODE_KIND_SPRITE
            || (node->kind == SR_3D_NODE_KIND_PARTICLES && ((const sr_3d_particles_t*)node->object)->count != 0);
        const uint32_t rank = draws && (node->scope & scope) != 0 ? sr_3d_world_next_part(world, node, 0, &submeshes, &unsorted) : 0;
        if (rank == 0)
        {
            node->drawn_alpha = 0;
            continue;
        }
        node->drawn_rank = (uint8_t)rank;
        node->drawn_unsorted = unsorted || !has_z_buffer;
        int64_t depth = 0;
        for (uint32_t k = 0; k < 3; ++k) { depth += ((int64_t)node->world.t[k] - camera->t[k]) * camera->m[k][2]; }
        node->drawn_depth = (sr_fixed_t)(depth >> SR_FIXED_SHIFT);
        *link = (uint16_t)i;
        link = &node->next_drawn;
    }
    *link = SR_3D_WORLD_NO_RUN;
    return first;
}

// Merges two sorted lists, either of which can be empty.
static uint32_t sr_3d_world_merge_drawn(const sr_3d_world_t* world, uint32_t a, uint32_t b)
{
    uint16_t first = SR_3D_WORLD_NO_RUN;
    uint16_t* link = &first;
    while (a != SR_3D_WORLD_NO_RUN && b != SR_3D_WORLD_NO_RUN)
    {
        uint32_t* from = sr_3d_world_drawn_before(world, a, b) ? &a : &b;
        *link = (uint16_t)*from;
        link = &sr_3d_world_at(world, *from)->next_drawn;
        *from = *link;
    }
    *link = (uint16_t)(a != SR_3D_WORLD_NO_RUN ? a : b);
    return first;
}

// Sorts a list: a merge sort of the stretches of it that are in order already, so that one in order
// is only walked. sorted[i] is empty or 2^i stretches merged. An index is 16 bits, so 16 hold them.
static uint32_t sr_3d_world_sort_drawn(const sr_3d_world_t* world, uint32_t first)
{
    enum { LEVELS = 16 };
    uint32_t sorted[LEVELS];
    for (uint32_t i = 0; i < LEVELS; ++i) { sorted[i] = SR_3D_WORLD_NO_RUN; }
    while (first != SR_3D_WORLD_NO_RUN)
    {
        uint32_t merged = first;
        uint32_t last = first;
        uint32_t next = sr_3d_world_at(world, last)->next_drawn;
        while (next != SR_3D_WORLD_NO_RUN && sr_3d_world_drawn_before(world, last, next))
        {
            last = next;
            next = sr_3d_world_at(world, last)->next_drawn;
        }
        sr_3d_world_at(world, last)->next_drawn = SR_3D_WORLD_NO_RUN;
        first = next;
        uint32_t i = 0;
        for (; sorted[i] != SR_3D_WORLD_NO_RUN; ++i)
        {
            merged = sr_3d_world_merge_drawn(world, sorted[i], merged);
            sorted[i] = SR_3D_WORLD_NO_RUN;
        }
        assert(i < LEVELS);
        sorted[i] = merged;
    }
    for (uint32_t i = 0; i < LEVELS; ++i) { first = sr_3d_world_merge_drawn(world, sorted[i], first); }
    return first;
}

// Where a draw is in its order. A node is in one list at a time, at its next part: each comes after
// the one before it, so a node with more than one waits in later until its next one's rank.
typedef struct
{
    uint32_t first;     // The nodes to draw from here on, sorted.
    uint32_t later;     // Those drawn at this rank whose next part has a greater one, in no order. Empty to begin with.
    uint32_t node;      // The node being drawn. None to begin with.
    uint32_t submeshes; // What of it is (sr_3d_draw_mesh_args_t::submeshes).
    uint32_t rank;      // The rank being drawn.
    bool has_z_buffer;  // As sr_3d_world_list_drawn() was given.
} sr_3d_world_order_t;

// Goes on to the next part to draw. Returns its node's index, or SR_3D_WORLD_NO_RUN after the last.
// It sets a node's drawn_alpha back to 0 once its last part is drawn.
static uint32_t sr_3d_world_order_next(const sr_3d_world_t* world, sr_3d_world_order_t* order)
{
    bool unsorted = false;
    if (order->node != SR_3D_WORLD_NO_RUN)
    {
        sr_3d_world_node_t* node = sr_3d_world_at(world, order->node);
        const uint32_t next = order->submeshes != 0 ? sr_3d_world_next_part(world, node, node->drawn_rank, &order->submeshes, &unsorted) : 0;
        if (next == 0)
        {
            node->drawn_alpha = 0;
        }
        else
        {
            node->drawn_rank = (uint8_t)next;
            node->drawn_unsorted = unsorted || !order->has_z_buffer;
            // An opaque part of a node that fades is drawn at the blended one's rank, just before it.
            if (sr_3d_world_drawn_rank(node) == order->rank) { return order->node; }
            node->next_drawn = (uint16_t)order->later;
            order->later = order->node;
        }
    }
    if (order->later != SR_3D_WORLD_NO_RUN
        && (order->first == SR_3D_WORLD_NO_RUN || sr_3d_world_drawn_rank(sr_3d_world_at(world, order->first)) != order->rank))
    {
        order->first = sr_3d_world_merge_drawn(world, order->first, sr_3d_world_sort_drawn(world, order->later));
        order->later = SR_3D_WORLD_NO_RUN;
    }
    order->node = order->first;
    if (order->node == SR_3D_WORLD_NO_RUN) { return SR_3D_WORLD_NO_RUN; }
    const sr_3d_world_node_t* node = sr_3d_world_at(world, order->node);
    order->first = node->next_drawn;
    order->rank = sr_3d_world_drawn_rank(node);
    sr_3d_world_next_part(world, node, node->drawn_rank - 1u, &order->submeshes, &unsorted);
    return order->node;
}

// The length of a transform's x (0) or y (1) axis, at least 1, as a sprite's scale of 0 isn't one.
static sr_fixed_t sr_3d_world_axis_length(const sr_3d_transform_t* transform, uint32_t axis)
{
    const sr_fixed_t x = transform->m[0][axis], y = transform->m[1][axis], z = transform->m[2][axis];
    uint64_t length;
    // Most aren't turned: then it is exact, without a square root.
    if ((z | (axis == 0 ? y : x)) == 0) { length = sr_3d_world_magnitude(axis == 0 ? x : y); }
    else
    {
        // Along its own direction.
        sr_3d_quaternion_t unit = { x, y, z, 0 };
        sr_3d_quaternion_normalize(&unit);
        length = (uint64_t)((int64_t)x * unit.x + (int64_t)y * unit.y + (int64_t)z * unit.z + SR_3D_QUATERNION_ONE / 2) >> SR_3D_QUATERNION_SHIFT;
    }
    return length == 0 ? 1 : length > (uint64_t)SR_FIXED_MAX ? SR_FIXED_MAX : (sr_fixed_t)length;
}

// Sets a sprite to a node's as the last draw placed it, not faded.
static void sr_3d_world_place_sprite(sr_3d_sprite_instance_t* sprite, const sr_3d_world_node_t* node)
{
    memset(sprite, 0, sizeof(*sprite));
    sprite->sprite = (const sr_3d_sprite_t*)node->object;
    memcpy(sprite->position, node->world.t, sizeof(sprite->position));
    sprite->frame = node->frame;
    if ((sprite->sprite->size[0] | sprite->sprite->size[1]) != 0)
    {
        for (uint32_t i = 0; i < 2; ++i) { sprite->scale[i] = sr_3d_world_axis_length(&node->world, i); }
    }
}

void sr_3d_world_node_sprite_instance(const sr_3d_world_t* world, sr_3d_world_node_handle_t node, sr_3d_sprite_instance_t* instance)
{
    assert(world != NULL && instance != NULL);
    const sr_3d_world_node_t* live = sr_3d_world_live_node(world, node);
    assert(live->kind == SR_3D_NODE_KIND_SPRITE && live->placed);
    sr_3d_world_place_sprite(instance, live);
}

// How many sprites are handed to sr_3d_draw_sprites() at a time, which copies them.
#define SR_3D_WORLD_STAGED_SPRITES 8

// Draws a node's particles as they are, or with its alpha and its scale as copies.
static void sr_3d_world_draw_particles(const sr_3d_world_t* world, const sr_3d_world_node_t* node, uint32_t alpha, sr_backbuffer_t* backbuffer, const sr_3d_world_draw_args_t* args)
{
    const sr_3d_particles_t* particles = (const sr_3d_particles_t*)node->object;
    sr_fixed_t scale[2];
    bool scaled = false;
    for (uint32_t i = 0; i < 2; ++i)
    {
        scale[i] = sr_3d_world_axis_length(&node->world, i);
        // A rotation rounds to a length a little off 1, which wouldn't show.
        scaled = scaled || scale[i] < SR_FIXED_1 - 8 || scale[i] > SR_FIXED_1 + 8;
    }
    if (alpha == 255 && !scaled)
    {
        sr_3d_draw_sprites(backbuffer, args->z_buffer, &world->drawn_camera, particles->sprites, particles->count, .run = args->run, .fog = world->fog);
        return;
    }
    sr_3d_sprite_instance_t sprites[SR_3D_WORLD_STAGED_SPRITES];
    for (uint32_t drawn = 0; drawn < particles->count;)
    {
        uint32_t count = particles->count - drawn;
        if (count > SR_3D_WORLD_STAGED_SPRITES) { count = SR_3D_WORLD_STAGED_SPRITES; }
        for (uint32_t i = 0; i < count; ++i)
        {
            sr_3d_sprite_instance_t* sprite = &sprites[i];
            *sprite = particles->sprites[drawn + i];
            sprite->fade = (uint8_t)(255 - ((255u - sprite->fade) * alpha + 127) / 255);
            for (uint32_t k = 0; scaled && k < 2; ++k)
            {
                // Rounded to nothing it would stand for 1.
                const sr_fixed_t size = SR_FIXED_MUL(sprite->scale[k], scale[k]);
                sprite->scale[k] = size != 0 ? size : 1;
            }
        }
        sr_3d_draw_sprites(backbuffer, args->z_buffer, &world->drawn_camera, sprites, count, .run = args->run, .fog = world->fog);
        drawn += count;
    }
}

void sr_3d_world_draw_with_args(sr_3d_world_t* world, sr_backbuffer_t* backbuffer, sr_3d_world_draw_args_t args)
{
    assert(world != NULL && backbuffer != NULL);
    assert(args.camera != NULL || world->camera != SR_3D_WORLD_NODE_NONE);
    assert(world->clear <= SR_3D_SCENE_CLEAR_COLOR);
    SR_PROBE_BEGIN(world_draw);

    sr_3d_world_place_nodes(world);

    uint32_t scope = SR_3D_NODE_SCOPE_ALL;
    if (args.camera != NULL) { world->drawn_camera = *args.camera; }
    else { scope = sr_3d_world_node_camera(world, backbuffer, &world->drawn_camera); }

    world->drawn_scope = scope;

    if (world->clear == SR_3D_SCENE_CLEAR_COLOR)
    {
        sr_3d_clear(backbuffer, args.z_buffer, sr_pack_pixel(world->background_color[0], world->background_color[1], world->background_color[2]),
            .image = (sr_backbuffer_t*)world->background_image);
    }
    else if (world->clear == SR_3D_SCENE_CLEAR_Z_BUFFER)
    {
        sr_3d_clear(backbuffer, args.z_buffer, 0, .z_buffer_only = true);
    }

    sr_3d_world_order_t order = { SR_3D_WORLD_NO_RUN, SR_3D_WORLD_NO_RUN, SR_3D_WORLD_NO_RUN, 0, 0, args.z_buffer != NULL };
    order.first = sr_3d_world_sort_drawn(world, sr_3d_world_list_drawn(world, scope, order.has_z_buffer));
    sr_3d_sprite_instance_t sprites[SR_3D_WORLD_STAGED_SPRITES];
    uint32_t sprites_count = 0;
    // The lights of the last mesh drawn, which the next one shares unless they depend on where it is.
    sr_3d_lighting_t lighting;
    uint32_t lit_scope = 0;
    bool lit_by_place = true;
    while (sr_3d_world_order_next(world, &order) != SR_3D_WORLD_NO_RUN)
    {
        const sr_3d_world_node_t* node = sr_3d_world_at(world, order.node);
        const uint32_t alpha = node->drawn_alpha;
        const bool is_mesh = node->kind == SR_3D_NODE_KIND_MESH;
        const bool is_sprite = node->kind == SR_3D_NODE_KIND_SPRITE;
        if (sprites_count == SR_3D_WORLD_STAGED_SPRITES || (!is_sprite && sprites_count != 0))
        {
            sr_3d_draw_sprites(backbuffer, args.z_buffer, &world->drawn_camera, sprites, sprites_count, .run = args.run, .fog = world->fog);
            sprites_count = 0;
        }
        if (is_mesh)
        {
            const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)node->object;
            if (lit_by_place || node->scope != lit_scope)
            {
                sr_fixed_t center[3];
                const sr_fixed_t radius = sr_3d_world_mesh_sphere(node, center);
                lit_by_place = sr_3d_world_light_sphere(world, center, radius, node->scope, &lighting);
                lit_scope = node->scope;
            }
            const sr_3d_material_t* materials[SR_3D_MESH_MAX_SUBMESHES];
            sr_3d_draw_mesh(backbuffer, args.z_buffer, &world->drawn_camera, &lighting,
                mesh, mesh->skin != NULL ? &node->pose : NULL, &node->world, .run = args.run,
                .materials = sr_3d_world_own_materials(world, node, materials), .fog = world->fog, .fade = (sr_fixed_t)(255 - alpha) * SR_FIXED_1 / 255, .submeshes = order.submeshes);
        }
        else if (!is_sprite)
        {
            sr_3d_world_draw_particles(world, node, alpha, backbuffer, &args);
        }
        else
        {
            sr_3d_sprite_instance_t* sprite = &sprites[sprites_count++];
            sr_3d_world_place_sprite(sprite, node);
            sprite->fade = (uint8_t)(255 - alpha);
        }
    }
    if (sprites_count != 0)
    {
        sr_3d_draw_sprites(backbuffer, args.z_buffer, &world->drawn_camera, sprites, sprites_count, .run = args.run, .fog = world->fog);
    }
    SR_PROBE_END(world_draw);
}

sr_3d_world_node_handle_t sr_3d_world_pick(const sr_3d_world_t* world, uint32_t scope, sr_fixed_t x, sr_fixed_t y, sr_3d_hit_t* hit)
{
    assert(world != NULL);
    // Before the first draw there is no camera to make a ray of.
    if (!sr_3d_world_live_node(world, world->root)->placed) { return SR_3D_WORLD_NODE_NONE; }
    sr_3d_ray_t ray;
    sr_3d_camera_ray(&ray, &world->drawn_camera, x, y);
    sr_3d_hit_t own;
    if (hit == NULL)
    {
        own.t = SR_FIXED_MAX;
        hit = &own;
    }
    sr_3d_world_node_handle_t picked = SR_3D_WORLD_NODE_NONE;
    for (sr_3d_world_node_handle_t n = world->root; n != SR_3D_WORLD_NODE_NONE;)
    {
        const sr_3d_world_node_t* node = sr_3d_world_live_node(world, n);
        const bool skipped = !node->placed || !node->pickable;
        if (!skipped && (node->scope & scope) != 0)
        {
            if (node->kind == SR_3D_NODE_KIND_MESH)
            {
                const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)node->object;
                if (sr_3d_pick_mesh(&ray, mesh, mesh->skin != NULL ? &node->pose : NULL, &node->world, hit)) { picked = n; }
            }
            else if (node->kind == SR_3D_NODE_KIND_SPRITE)
            {
                sr_3d_sprite_instance_t sprite;
                sr_3d_world_place_sprite(&sprite, node);
                if (sr_3d_pick_sprite(&ray, &world->drawn_camera, &sprite, hit)) { picked = n; }
            }
        }
        n = sr_3d_world_node_next(world, world->root, n, skipped);
    }
    return picked;
}

sr_3d_world_t* sr_3d_world_create(const sr_3d_scene_t* scene, sr_allocator_t allocator)
{
    assert(allocator.allocate != NULL && allocator.free != NULL);
    sr_3d_world_t* world = (sr_3d_world_t*)allocator.allocate(allocator.data, sizeof(sr_3d_world_t));
    if (world == NULL) { return NULL; }
    memset(world, 0, sizeof(*world));
    world->allocator = allocator;
    world->nodes.chunk_size = (uint32_t)(SR_3D_WORLD_CHUNK_NODES * sizeof(sr_3d_world_node_t));
    world->animators.chunk_size = (uint32_t)(SR_3D_WORLD_CHUNK_ANIMATORS * sizeof(sr_3d_world_animator_t));
    world->copies.chunk_size = (uint32_t)(SR_3D_WORLD_CHUNK_COPIES * sizeof(sr_3d_world_copy_t));
    world->particles.chunk_size = (uint32_t)(SR_3D_WORLD_CHUNK_PARTICLES * sizeof(sr_3d_world_particles_t));
    world->free_run = SR_3D_WORLD_NO_RUN;
    world->first_light = SR_3D_WORLD_NO_RUN;
    if (scene != NULL)
    {
        world->fog = scene->fog;
        world->background_image = scene->background_image;
        memcpy(world->background_color, scene->background_color, sizeof(world->background_color));
        world->clear = scene->clear;
    }

    world->root = sr_3d_world_make_instance(world, scene != NULL ? scene->environment : NULL);
    if (world->root == SR_3D_WORLD_NODE_NONE)
    {
        allocator.free(allocator.data, world);
        return NULL;
    }
    if (scene != NULL)
    {
        world->camera = sr_3d_world_instance_node(world, world->root, scene->camera);
        assert(world->camera == SR_3D_WORLD_NODE_NONE || sr_3d_world_node(world, world->camera)->kind == SR_3D_NODE_KIND_CAMERA);
    }
    return world;
}

void sr_3d_world_destroy(sr_3d_world_t* world)
{
    if (world == NULL) { return; }
    const sr_allocator_t allocator = world->allocator;
    sr_3d_world_pool_free(&world->nodes, allocator);
    sr_3d_world_pool_free(&world->animators, allocator);
    sr_3d_world_pool_free(&world->copies, allocator);
    const uint32_t particles_count = world->particles.chunks_count * SR_3D_WORLD_CHUNK_PARTICLES;
    for (uint32_t i = 0; i < particles_count; ++i) { sr_3d_particles_destroy(sr_3d_world_particles_at(world, i)->system); }
    sr_3d_world_pool_free(&world->particles, allocator);
    allocator.free(allocator.data, world);
}

#if defined(_MSC_VER) && !defined(__clang__)
#pragma warning(pop)
#endif

#endif // SR_3D_SCENE_IMPLEMENTATION

/*
    zlib License

    Copyright (c) 2026 Michael Steliaros

    This software is provided 'as-is', without any express or implied
    warranty. In no event will the authors be held liable for any damages
    arising from the use of this software.

    Permission is granted to anyone to use this software for any purpose,
    including commercial applications, and to alter it and redistribute it
    freely, subject to the following restrictions:

    1. The origin of this software must not be misrepresented; you must not
       claim that you wrote the original software. If you use this software
       in a product, an acknowledgment in the product documentation would be
       appreciated but is not required.
    2. Altered source versions must be plainly marked as such, and must not be
       misrepresented as being the original software.
    3. This notice may not be removed or altered from any source distribution.
*/
