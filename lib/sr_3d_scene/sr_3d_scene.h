// SPDX-License-Identifier: Zlib
// Copyright (c) 2026 Michael Steliaros. The licence is at the end of this file.

#ifndef SR_3D_SCENE_H_
#define SR_3D_SCENE_H_

#include "sr_3d.h"
#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *  @file sr_3d_scene.h
 *  A scene graph for sr_3d.h, in a single header: nodes that place meshes, sprites, cameras and
 *  lights.
 *
 *  - **Prefabs** (sr_3d_prefab_t) are nodes and their animations, read-only: a game element, such
 *    as a goblin, or a whole environment.
 *  - **Scenes** (sr_3d_scene_t) are a prefab, the environment, with the camera, fog and clear it is
 *    drawn with.
 *  - **Worlds** (sr_3d_world_t) hold nodes as the game changes them. A handle (sr_3d_handle_t)
 *    names a node of a world. A handle kept after its node has gone is caught rather than naming
 *    another node.
 *
 *  It is being built in steps. So far it has every type, and makes and destroys a world that holds
 *  its root node alone. Nothing instantiates prefabs, plays their animations or draws a world yet.
 *
 *  It needs sr_backbuffer.h and sr_3d.h. Define SR_3D_SCENE_IMPLEMENTATION before including it in
 *  exactly one file. A world's life:
 *  @code
 *  sr_3d_world_t* world = sr_3d_world_create(&level, allocator);
 *  sr_3d_world_node(world, world->root)->placement.position[1] = SR_FIXED_1;
 *  // ...
 *  sr_3d_world_destroy(world);
 *  @endcode
 */

/**
 *  How many nodes each of a world's blocks of memory holds: a power of two, up to 32768. A world
 *  allocates this many at a time, about 4.5 KB on the ESP32 at the default of 32. Set it the same
 *  in every file that includes this one.
 */
#ifndef SR_3D_SCENE_CHUNK_NODES
#define SR_3D_SCENE_CHUNK_NODES 32
#endif

/** An index of a prefab's that names nothing: a root's parent, no animation, no camera. */
#define SR_3D_SCENE_NONE 0xffff

/** sr_3d_prefab_node_t::bone of a node that hangs from its parent, not from a bone. */
#define SR_3D_SCENE_NO_BONE 0xff

/** A scope with every bit set, so that it meets every scope but 0: the one to use by default. */
#define SR_3D_SCENE_SCOPE_ALL 0xffffffffu

/** sr_3d_prefab_node_t::kind: a group, which only places its children. Its object is NULL. */
#define SR_3D_SCENE_NODE_GROUP 0

/** sr_3d_prefab_node_t::kind: a mesh. Its object is a const sr_3d_mesh_t*. */
#define SR_3D_SCENE_NODE_MESH 1

/** sr_3d_prefab_node_t::kind: a sprite. Its object is a const sr_3d_sprite_t*. */
#define SR_3D_SCENE_NODE_SPRITE 2

/** sr_3d_prefab_node_t::kind: a camera. Its object is a const sr_3d_scene_camera_t*. */
#define SR_3D_SCENE_NODE_CAMERA 3

/** sr_3d_prefab_node_t::kind: a light. Its object is a const sr_3d_scene_light_t*. */
#define SR_3D_SCENE_NODE_LIGHT 4

/** sr_3d_prefab_node_t::flags: the node starts hidden, and its subtree with it. */
#define SR_3D_SCENE_HIDDEN 1

/** sr_3d_prefab_node_t::flags: neither the node nor its subtree is picked. */
#define SR_3D_SCENE_UNPICKABLE 2

/**
 *  A node of a prefab: where it is in its parent's space, and at most one thing that it holds.
 *  What would hold two, such as a lamp's mesh and its light, is two nodes, one the other's child.
 */
typedef struct
{
    sr_3d_placement_t placement;    ///< Where it is in its parent's space. One on a bone is placed in its parent's mesh's space, against the mesh at rest.
    const void* object;             ///< What it holds, by its kind, or NULL for a group.
    uint32_t id;                    ///< What a game finds it by, such as a hash of its name, or 0 for none. Ids needn't be unique.
    uint32_t scope;                 ///< Which cameras draw it, lights light it and picks reach it: those whose scope shares a bit with it. SR_3D_SCENE_SCOPE_ALL for all.
    uint16_t parent;                ///< Its parent's index in the prefab, less than its own, or SR_3D_SCENE_NONE for a root.
    uint16_t frame;                 ///< A sprite's frame of its sheet.
    uint16_t animation;             ///< For a mesh with a skin, the prefab's animation that the skin follows. SR_3D_SCENE_NONE for none.
    uint8_t bone;                   ///< The bone of its parent's skin that it hangs from, or SR_3D_SCENE_NO_BONE.
    uint8_t kind;                   ///< What it holds: SR_3D_SCENE_NODE_GROUP (0) to SR_3D_SCENE_NODE_LIGHT.
    uint8_t flags;                  ///< SR_3D_SCENE_HIDDEN and SR_3D_SCENE_UNPICKABLE, or 0.
    uint8_t alpha;                  ///< How opaque it is, from 0 for invisible to 255 for opaque. Its ancestors' are multiplied in.
} sr_3d_prefab_node_t;

/**
 *  A camera that a node holds. The node places it: it looks down the node's -z axis, with +y up.
 *  The aspect isn't here, as it is the viewport's.
 */
typedef struct
{
    sr_fixed_t fovy;    ///< Perspective: the vertical field of view in degrees. Orthographic: the height it sees in world units.
    sr_fixed_t near;    ///< The distance to the near plane, more than 0 for a perspective projection.
    sr_fixed_t far;     ///< The distance to the far plane, more than near.
    uint32_t scope;     ///< It draws the nodes whose scope shares a bit with this.
    uint8_t type;       ///< SR_3D_PROJECTION_PERSPECTIVE (0) or SR_3D_PROJECTION_ORTHOGRAPHIC.
} sr_3d_scene_camera_t;

/** sr_3d_scene_light_t::type: an ambient light, which reaches everything from every side. */
#define SR_3D_SCENE_LIGHT_AMBIENT 0

/** sr_3d_scene_light_t::type: a directional light, which shines down its node's -z axis. */
#define SR_3D_SCENE_LIGHT_DIRECTIONAL 1

/** sr_3d_scene_light_t::type: an omni light, which shines every way from its node's position. */
#define SR_3D_SCENE_LIGHT_OMNI 2

/** sr_3d_scene_light_t::type: a spot light, which shines a cone down its node's -z axis. */
#define SR_3D_SCENE_LIGHT_SPOT 3

/**
 *  A light that a node holds and places. sr_3d lights with one directional light, so the other
 *  types are held but light nothing.
 */
typedef struct
{
    sr_3d_color_t color;            ///< Its colour, with its intensity multiplied in.
    sr_fixed_t attenuation[3];      ///< Omni and spot: the constant, linear and quadratic attenuation, as M3G's.
    sr_fixed_t spot_angle;          ///< Spot: half its cone's angle in degrees.
    sr_fixed_t spot_exponent;       ///< Spot: how fast it falls off towards the cone's edge.
    uint32_t scope;                 ///< It lights the nodes whose scope shares a bit with this.
    uint8_t type;                   ///< SR_3D_SCENE_LIGHT_AMBIENT (0) to SR_3D_SCENE_LIGHT_SPOT.
} sr_3d_scene_light_t;

/** sr_3d_prefab_channel_t::property: a node's position. 3 values, each an sr_fixed_t. */
#define SR_3D_SCENE_TRANSLATION 0

/** sr_3d_prefab_channel_t::property: a node's rotation. 4 values, an sr_3d_quaternion_t's. */
#define SR_3D_SCENE_ROTATION 1

/** sr_3d_prefab_channel_t::property: a node's scale. 3 values, each an sr_fixed_t and none 0. */
#define SR_3D_SCENE_SCALE 2

/** sr_3d_prefab_channel_t::property: whether a node is visible. 1 value, 0 to hide it, held between key frames rather than blended. */
#define SR_3D_SCENE_VISIBLE 3

/** sr_3d_prefab_channel_t::property: a node's alpha. 1 value from 0 to 255, blended. */
#define SR_3D_SCENE_ALPHA 4

/** sr_3d_prefab_channel_t::property: a sprite's frame. 1 value, held between key frames rather than blended. */
#define SR_3D_SCENE_FRAME 5

/** What one channel of an animation changes: a property of a node. */
typedef struct
{
    uint16_t node;      ///< The node, by its index in the prefab.
    uint8_t property;   ///< What changes: SR_3D_SCENE_TRANSLATION (0) to SR_3D_SCENE_FRAME.
    uint8_t reserved;   ///< 0.
} sr_3d_prefab_channel_t;

/**
 *  An animation of a prefab's nodes: channels that share their key frames, and clips that are runs
 *  of those frames, as a mesh's clips are of its skin's. A key frame holds every channel's values,
 *  one channel after another:
 *  @code
 *  channels:  node 3 translation | node 3 rotation | node 5 alpha
 *  frame 0:   x y z              | x y z w         | a              values_count = 8
 *  frame 1:   x y z              | x y z w         | a
 *  @endcode
 */
typedef struct
{
    const sr_3d_prefab_channel_t* channels; ///< What the values change, or NULL with no channels.
    const int32_t* frames;                  ///< The key frames: frames_count * values_count values.
    const sr_3d_animation_clip_t* clips;    ///< The clips, runs of the key frames.
    uint16_t channels_count;                ///< How many channels there are, or 0 for an animation that only skins follow.
    uint16_t values_count;                  ///< How many values a key frame has: the sum of its channels'.
    uint16_t frames_count;                  ///< How many key frames there are.
    uint16_t clips_count;                   ///< How many clips there are.
    uint16_t node;                          ///< The node that it is played on, at most one animation a node, or SR_3D_SCENE_NONE for the group that holds the instance.
} sr_3d_prefab_animation_t;

/**
 *  Nodes and their animations, to make instances of. It is read-only: a const struct in a header,
 *  or one a pack holds. It must stay valid while any world has nodes of it.
 */
typedef struct
{
    const sr_3d_prefab_node_t* nodes;           ///< The nodes, parents before their children.
    const sr_3d_prefab_animation_t* animations; ///< The animations, or NULL for none.
    uint16_t nodes_count;                       ///< How many nodes there are.
    uint16_t animations_count;                  ///< How many animations there are.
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
    uint16_t camera;                            ///< The environment's camera node, by its index, or SR_3D_SCENE_NONE.
    uint8_t clear;                              ///< What a frame clears first: SR_3D_SCENE_CLEAR_NONE (0) to SR_3D_SCENE_CLEAR_COLOR.
    uint8_t background_color[3];                ///< The background's red, green and blue, each 0 to 255.
} sr_3d_scene_t;

/**
 *  Names a node of a world. It is that world's alone. Once its node is removed it names none: the
 *  next node in its place has another handle, until that place has been used 65535 times.
 */
typedef uint32_t sr_3d_handle_t;

/** A handle that names no node. It is 0, so a zeroed handle is none. */
#define SR_3D_HANDLE_NONE 0

/**
 *  A node of a world, from sr_3d_world_node(). The fields from placement to pickable are the
 *  caller's to change, whenever it likes. The others are to read, or the library's.
 */
typedef struct
{
    sr_3d_placement_t placement;    ///< Where it is in its parent's space. One on a bone is placed in its parent's mesh's space, against the mesh at rest.
    sr_3d_pose_t pose;              ///< The pose of a mesh with a skin.
    uint32_t id;                    ///< What it is found by, or 0 for none.
    uint32_t scope;                 ///< Which cameras draw it, lights light it and picks reach it: those whose scope shares a bit with it.
    uint16_t frame;                 ///< A sprite's frame of its sheet.
    uint8_t alpha;                  ///< How opaque it is, from 0 to 255. Its ancestors' are multiplied in.
    bool visible;                   ///< False hides it and its subtree.
    bool pickable;                  ///< False leaves it and its subtree out of picks.
    uint8_t kind;                   ///< To read: what it holds, SR_3D_SCENE_NODE_GROUP (0) to SR_3D_SCENE_NODE_LIGHT.
    uint8_t bone;                   ///< To read: the bone of its parent's skin that it hangs from, or SR_3D_SCENE_NO_BONE.
    const void* object;             ///< To read: what it holds, by its kind, or NULL for a group.
    sr_3d_handle_t parent;          ///< To read: its parent, or SR_3D_HANDLE_NONE for the world's root alone.
    sr_3d_handle_t first_child;     ///< To read: its first child, or SR_3D_HANDLE_NONE.
    sr_3d_handle_t next_sibling;    ///< To read: its parent's next child, or SR_3D_HANDLE_NONE.
    sr_3d_transform_t world;        ///< To read: its transform to world space, as the last draw made it.
    uint16_t generation;            ///< Internal: the half of its handle that tells it from the nodes before and after it in its place. Never 0.
    uint16_t run;                   ///< Internal: the first index of the run it was made in, or in a free run's first place the next free run's.
    uint16_t run_count;             ///< Internal: in a run's first place, how many nodes the run has.
    uint16_t run_live;              ///< Internal: in a run's first place, how many of its nodes aren't removed. 0 for a free run.
} sr_3d_world_node_t;

/** Items in blocks that never move, found through a table of pointers to them. Internal. */
typedef struct
{
    void** chunks;              ///< The table: each block's address.
    uint32_t chunks_count;      ///< How many blocks there are.
    uint32_t chunks_capacity;   ///< How many the table has room for.
    uint32_t chunk_size;        ///< How many bytes a block has.
} sr_3d_scene_pool_t;

/**
 *  The nodes of a scene as a game changes them: see sr_3d_world_create(). The fields from camera
 *  to clear are the caller's to change, and are set from the scene to begin with. The others are
 *  to read, or the library's.
 */
typedef struct
{
    sr_3d_handle_t camera;                      ///< The camera node that it is drawn through, or SR_3D_HANDLE_NONE.
    const sr_3d_fog_t* fog;                     ///< Every mesh's and sprite's fog, or NULL for none.
    const sr_backbuffer_t* background_image;    ///< Drawn behind everything, or NULL for none.
    uint8_t background_color[3];                ///< The background's red, green and blue, each 0 to 255.
    uint8_t clear;                              ///< What a frame clears first: SR_3D_SCENE_CLEAR_NONE (0) to SR_3D_SCENE_CLEAR_COLOR.
    sr_3d_handle_t root;                        ///< To read: the node that every other is under, a group.
    sr_3d_camera_t drawn_camera;                ///< To read: the camera that the last draw drew through.
    sr_3d_light_t drawn_light;                  ///< To read: the light that the last draw lit with.
    sr_allocator_t allocator;                   ///< Internal: where its memory comes from.
    sr_3d_scene_pool_t nodes;                   ///< Internal: its nodes.
    uint16_t free_run;                          ///< Internal: the first index of the first free run of nodes, or SR_3D_SCENE_NONE.
} sr_3d_world_t;

/**
 *  Makes a world, with the scene's fog, background and clear. The scene's environment isn't
 *  instantiated yet: the world holds its root alone, a group at the identity, and its camera is
 *  SR_3D_HANDLE_NONE.
 *  @param scene        the scene, whose fog and background image must stay valid while the world
 *                      uses them; or NULL for neither, with nothing cleared.
 *  @param allocator    the allocator for the world: a small block for itself, then blocks of
 *                      SR_3D_SCENE_CHUNK_NODES nodes and a table of them, as it needs them. It
 *                      keeps them all until it is destroyed.
 *  @return the world, or NULL if an allocation fails, which leaves nothing allocated.
 */
sr_3d_world_t* sr_3d_world_create(const sr_3d_scene_t* scene, sr_allocator_t allocator);

/**
 *  Destroys a world and frees its memory. Its handles and the pointers to its nodes can't be used
 *  after it.
 *  @param world    the world, or NULL to do nothing.
 */
void sr_3d_world_destroy(sr_3d_world_t* world);

/**
 *  Gives a handle's node. The pointer stays valid until the node is removed or the world is
 *  destroyed: nodes never move, however many are added.
 *  @param world    the world.
 *  @param node     the node's handle, one of this world's.
 *  @return the node, or NULL if it was removed or the handle is SR_3D_HANDLE_NONE.
 */
sr_3d_world_node_t* sr_3d_world_node(const sr_3d_world_t* world, sr_3d_handle_t node);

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

#if SR_3D_SCENE_CHUNK_NODES < 1 || SR_3D_SCENE_CHUNK_NODES > 32768 || (SR_3D_SCENE_CHUNK_NODES & (SR_3D_SCENE_CHUNK_NODES - 1)) != 0
#error "SR_3D_SCENE_CHUNK_NODES must be a power of two, from 1 to 32768"
#endif

// The most blocks of nodes a world can have: an index is 16 bits, and SR_3D_SCENE_NONE is none.
#define SR_3D_SCENE_MAX_CHUNKS (SR_3D_SCENE_NONE / SR_3D_SCENE_CHUNK_NODES)

// Adds count blocks, zeroed, to a pool. If one can't be allocated the pool is as it was and
// nothing is kept.
static bool sr_3d_scene_pool_grow(sr_3d_scene_pool_t* pool, sr_allocator_t allocator, uint32_t count)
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

static void sr_3d_scene_pool_free(sr_3d_scene_pool_t* pool, sr_allocator_t allocator)
{
    for (uint32_t i = 0; i < pool->chunks_count; ++i) { allocator.free(allocator.data, pool->chunks[i]); }
    if (pool->chunks != NULL) { allocator.free(allocator.data, pool->chunks); }
    memset(pool, 0, sizeof(*pool));
}

// The node at an index, which must be in the pool, removed or not.
static sr_3d_world_node_t* sr_3d_world_at(const sr_3d_world_t* world, uint32_t index)
{
    assert(index / SR_3D_SCENE_CHUNK_NODES < world->nodes.chunks_count);
    return (sr_3d_world_node_t*)world->nodes.chunks[index / SR_3D_SCENE_CHUNK_NODES] + index % SR_3D_SCENE_CHUNK_NODES;
}

static sr_3d_handle_t sr_3d_world_handle(const sr_3d_world_t* world, uint32_t index)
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
    uint32_t previous = SR_3D_SCENE_NONE;
    uint32_t next = world->free_run;
    while (next < first)
    {
        previous = next;
        next = sr_3d_world_at(world, next)->run;
    }
    assert(next == SR_3D_SCENE_NONE || first + count <= next);
    if (next != SR_3D_SCENE_NONE && first + count == next)
    {
        const sr_3d_world_node_t* after = sr_3d_world_at(world, next);
        count += after->run_count;
        next = after->run;
    }
    if (previous != SR_3D_SCENE_NONE)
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
// or else new nodes at the end. They are zeroed but for their handles' part and the run's.
// Returns the first's index, or SR_3D_SCENE_NONE with the world as it was if there is no memory
// or index left for them.
static uint32_t sr_3d_world_take_run(sr_3d_world_t* world, uint32_t count)
{
    assert(count > 0);
    const uint32_t nodes_count = world->nodes.chunks_count * SR_3D_SCENE_CHUNK_NODES;
    uint32_t previous = SR_3D_SCENE_NONE;
    uint32_t first = world->free_run;
    uint32_t at_end = 0;    // How many nodes are free at the end, which new ones add to.
    while (first != SR_3D_SCENE_NONE)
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

    if (first == SR_3D_SCENE_NONE || at_end != 0)
    {
        if (count > SR_3D_SCENE_NONE) { return SR_3D_SCENE_NONE; }
        const uint32_t chunks = (count - at_end + SR_3D_SCENE_CHUNK_NODES - 1) / SR_3D_SCENE_CHUNK_NODES;
        if (world->nodes.chunks_count + chunks > SR_3D_SCENE_MAX_CHUNKS) { return SR_3D_SCENE_NONE; }
        if (!sr_3d_scene_pool_grow(&world->nodes, world->allocator, chunks)) { return SR_3D_SCENE_NONE; }
        for (uint32_t i = 0; i < chunks * SR_3D_SCENE_CHUNK_NODES; ++i) { sr_3d_world_at(world, nodes_count + i)->generation = 1; }
        sr_3d_world_free_run(world, nodes_count, chunks * SR_3D_SCENE_CHUNK_NODES);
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
    if (previous != SR_3D_SCENE_NONE) { sr_3d_world_at(world, previous)->run = (uint16_t)next; }
    else { world->free_run = (uint16_t)next; }

    for (uint32_t i = first; i < first + count; ++i)
    {
        sr_3d_world_node_t* node = sr_3d_world_at(world, i);
        const uint16_t generation = node->generation;
        memset(node, 0, sizeof(*node));
        node->generation = generation;
        node->run = (uint16_t)first;
    }
    sr_3d_world_node_t* node = sr_3d_world_at(world, first);
    node->run_count = (uint16_t)count;
    node->run_live = (uint16_t)count;
    return first;
}

// Ends a node: its handle names nothing from here on. Its run is freed with its last node, so
// until then no other node takes its place. Unlinking it from the tree is the caller's.
static void sr_3d_world_end_node(sr_3d_world_t* world, uint32_t index)
{
    sr_3d_world_node_t* node = sr_3d_world_at(world, index);
    node->generation = node->generation == UINT16_MAX ? 1 : (uint16_t)(node->generation + 1);
    const uint32_t first = node->run;
    sr_3d_world_node_t* run = sr_3d_world_at(world, first);
    assert(run->run_live > 0);
    if (--run->run_live == 0) { sr_3d_world_free_run(world, first, run->run_count); }
}

sr_3d_world_node_t* sr_3d_world_node(const sr_3d_world_t* world, sr_3d_handle_t node)
{
    assert(world != NULL);
    const uint32_t index = node & 0xffff;
    if (index >= world->nodes.chunks_count * SR_3D_SCENE_CHUNK_NODES) { return NULL; }
    sr_3d_world_node_t* found = sr_3d_world_at(world, index);
    return found->generation == node >> 16 ? found : NULL;
}

sr_3d_world_t* sr_3d_world_create(const sr_3d_scene_t* scene, sr_allocator_t allocator)
{
    assert(allocator.allocate != NULL && allocator.free != NULL);
    sr_3d_world_t* world = (sr_3d_world_t*)allocator.allocate(allocator.data, sizeof(sr_3d_world_t));
    if (world == NULL) { return NULL; }
    memset(world, 0, sizeof(*world));
    world->allocator = allocator;
    world->nodes.chunk_size = (uint32_t)(SR_3D_SCENE_CHUNK_NODES * sizeof(sr_3d_world_node_t));
    world->free_run = SR_3D_SCENE_NONE;
    if (scene != NULL)
    {
        world->fog = scene->fog;
        world->background_image = scene->background_image;
        memcpy(world->background_color, scene->background_color, sizeof(world->background_color));
        world->clear = scene->clear;
    }

    const uint32_t index = sr_3d_world_take_run(world, 1);
    if (index == SR_3D_SCENE_NONE)
    {
        allocator.free(allocator.data, world);
        return NULL;
    }
    sr_3d_world_node_t* root = sr_3d_world_at(world, index);
    root->placement.rotation.w = SR_3D_QUATERNION_ONE;
    for (uint32_t i = 0; i < 3; ++i) { root->placement.scale[i] = SR_FIXED_1; }
    root->scope = SR_3D_SCENE_SCOPE_ALL;
    root->alpha = 255;
    root->visible = true;
    root->pickable = true;
    root->bone = SR_3D_SCENE_NO_BONE;
    sr_3d_transform_identity(&root->world);
    world->root = sr_3d_world_handle(world, index);
    return world;
}

void sr_3d_world_destroy(sr_3d_world_t* world)
{
    if (world == NULL) { return; }
    const sr_allocator_t allocator = world->allocator;
    sr_3d_scene_pool_free(&world->nodes, allocator);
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
