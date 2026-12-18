// Part of the check driver (check.c): sr_3d_scene.h's storage of nodes, against a plain model.
//
// Runs of nodes are internal to the library, so this file builds an implementation of its own to
// reach its static functions. Its public functions take other names here, as the driver links
// apps/shared's implementation too: one added to the library is renamed below.
#define sr_3d_world_create check_scene_world_create
#define sr_3d_world_destroy check_scene_world_destroy
#define sr_3d_world_node check_scene_world_node
#define SR_3D_SCENE_IMPLEMENTATION
#include "sr_3d_scene.h"
#include "check_scene.h"
#include <stdio.h>
#include <stdlib.h>

#define MODEL_NODES 4096
#define MODEL_RUNS 256
#define MODEL_STALE 1024

// What the world should hold. A node's place is used from its run's being taken until the last of
// the run's nodes ends.
static struct
{
    uint32_t nodes_count;                   // How many the world's blocks have room for.
    bool used[MODEL_NODES];
    sr_3d_handle_t handles[MODEL_NODES];    // SR_3D_HANDLE_NONE for a node that has ended.
    sr_3d_world_node_t* nodes[MODEL_NODES]; // Where each was when it was taken.
    struct { uint32_t first, count, live; } runs[MODEL_RUNS];
    uint32_t runs_count;
    sr_3d_handle_t stale[MODEL_STALE];      // The last handles whose nodes ended.
    uint32_t stale_count;
} model;

static uint32_t random_state;
static bool failed;

// Fails the countdown'th allocation (0: the next), and counts the blocks not freed.
static int32_t countdown;
static int32_t live_blocks;

static void* scene_allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    if (countdown-- == 0) { return NULL; }
    ++live_blocks;
    // Not zeroed, for the library to show that it doesn't count on it.
    void* p = malloc(size);
    if (p != NULL) { memset(p, 0xa5, size); }
    return p;
}

static void scene_free(sr_handle_t data, void* p)
{
    SR_UNUSED(data);
    if (p == NULL) { return; }
    --live_blocks;
    free(p);
}

static const sr_allocator_t scene_allocator = { { NULL }, &scene_allocate, &scene_free, NULL };

static void expect(bool right, const char* what)
{
    if (right) { return; }
    if (!failed) { fprintf(stderr, "sr_3d_scene.h's storage: %s\n", what); }
    failed = true;
}

static uint32_t random_below(uint32_t limit)
{
    random_state = random_state * 1664525u + 1013904223u;
    return (random_state >> 8) % limit;
}

// The world against the model: its free list is the gaps between used places, each whole; every
// live handle gives the node it did, at the same address with what was written there; and no
// handle of a node that ended gives one.
static void compare(const sr_3d_world_t* world)
{
    expect(world->nodes.chunks_count * SR_3D_SCENE_CHUNK_NODES == model.nodes_count, "other than the nodes it needs");
    uint32_t free_run = world->free_run;
    for (uint32_t i = 0; i < model.nodes_count && !failed;)
    {
        if (model.used[i])
        {
            const sr_3d_handle_t handle = model.handles[i];
            if (handle != SR_3D_HANDLE_NONE)
            {
                const sr_3d_world_node_t* node = sr_3d_world_node(world, handle);
                expect(node != NULL && node == model.nodes[i], "a live handle's node moved or is gone");
                expect(failed || node->id == handle, "a live node was written over");
            }
            ++i;
            continue;
        }
        uint32_t end = i;
        while (end < model.nodes_count && !model.used[end]) { ++end; }
        expect(free_run == i, "a free run is missing, or not merged with its neighbour");
        if (failed) { return; }
        const sr_3d_world_node_t* node = sr_3d_world_at(world, i);
        expect(node->run_count == end - i && node->run_live == 0, "a free run of the wrong length");
        free_run = node->run;
        i = end;
    }
    expect(free_run == SR_3D_SCENE_NONE, "a free run past the last");
    for (uint32_t i = 0; i < model.stale_count && i < MODEL_STALE; ++i)
    {
        expect(sr_3d_world_node(world, model.stale[i]) == NULL, "a removed node's handle gives a node");
    }
}

static void model_taken(sr_3d_world_t* world, uint32_t first, uint32_t count)
{
    model.runs[model.runs_count].first = first;
    model.runs[model.runs_count].count = count;
    model.runs[model.runs_count].live = count;
    ++model.runs_count;
    for (uint32_t i = first; i < first + count; ++i)
    {
        const sr_3d_handle_t handle = sr_3d_world_handle(world, i);
        sr_3d_world_node_t* node = sr_3d_world_node(world, handle);
        expect(node != NULL && (handle >> 16) != 0, "a taken node's handle gives none");
        if (failed) { return; }
        node->id = handle;
        model.used[i] = true;
        model.handles[i] = handle;
        model.nodes[i] = node;
    }
}

// Takes a run where the model says first fit puts it, after each allocation it makes has failed in
// turn and left the world as it was.
static void take(sr_3d_world_t* world, uint32_t count)
{
    uint32_t expected = 0;
    uint32_t room = 0;
    for (uint32_t i = 0; i < model.nodes_count && room < count; ++i)
    {
        if (model.used[i]) { expected = i + 1; room = 0; }
        else { ++room; }
    }
    uint32_t nodes_count = model.nodes_count;
    while (nodes_count < expected + count) { nodes_count += SR_3D_SCENE_CHUNK_NODES; }

    for (int32_t allocation = 0; !failed; ++allocation)
    {
        const int32_t blocks = live_blocks;
        void** const table = world->nodes.chunks;
        const uint32_t capacity = world->nodes.chunks_capacity;
        countdown = allocation;
        const uint32_t first = sr_3d_world_take_run(world, count);
        const bool refused = countdown < 0;
        countdown = INT32_MAX;
        if (refused)
        {
            expect(first == SR_3D_SCENE_NONE, "a run taken though an allocation failed");
            expect(live_blocks == blocks && world->nodes.chunks == table && world->nodes.chunks_capacity == capacity, "a failed allocation changed the pool");
            compare(world);
            continue;
        }
        expect(first == expected, "a run taken elsewhere than the first with room");
        if (failed) { return; }
        model.nodes_count = nodes_count;
        model_taken(world, first, count);
        return;
    }
}

// Ends one live node of a run.
static void end_one(sr_3d_world_t* world, uint32_t run)
{
    const uint32_t first = model.runs[run].first;
    const uint32_t count = model.runs[run].count;
    uint32_t i = random_below(count);
    while (model.handles[first + i] == SR_3D_HANDLE_NONE) { i = (i + 1) % count; }
    model.stale[model.stale_count++ % MODEL_STALE] = model.handles[first + i];
    model.handles[first + i] = SR_3D_HANDLE_NONE;
    sr_3d_world_end_node(world, first + i);
    if (--model.runs[run].live == 0)
    {
        for (uint32_t k = first; k < first + count; ++k) { model.used[k] = false; }
        model.runs[run] = model.runs[--model.runs_count];
    }
}

// Runs taken and ended in a random order, growing for a while, then shrinking, to nothing but the
// root at the end.
static void check_random_runs(uint32_t seed)
{
    memset(&model, 0, sizeof(model));
    random_state = seed;
    countdown = INT32_MAX;
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    model.nodes_count = SR_3D_SCENE_CHUNK_NODES;
    model_taken(world, world->root & 0xffff, 1);
    for (uint32_t step = 0; step < 3000 && !failed; ++step)
    {
        const uint32_t taking = (step / 500) % 2 == 0 ? 60 : 30;    // Percent.
        if (random_below(100) < taking && model.runs_count < MODEL_RUNS)
        {
            // Mostly a prefab's few nodes, at times more than a block.
            const uint32_t count = 1 + random_below(random_below(10) == 0 ? 3 * SR_3D_SCENE_CHUNK_NODES : 12);
            if (model.nodes_count + count + SR_3D_SCENE_CHUNK_NODES < MODEL_NODES) { take(world, count); }
        }
        else if (model.runs_count > 1)
        {
            // Run 0 is the root's. All of a run as a rule, at times one node of it.
            const uint32_t run = 1 + random_below(model.runs_count - 1);
            for (uint32_t ends = random_below(4) == 0 ? 1 : model.runs[run].live; ends != 0; --ends) { end_one(world, run); }
        }
        compare(world);
    }
    while (model.runs_count > 1 && !failed) { end_one(world, 1 + random_below(model.runs_count - 1)); compare(world); }
    expect(failed || (world->free_run == 1 && sr_3d_world_at(world, 1)->run_count == model.nodes_count - 1), "the free runs didn't merge into one");
    expect(sr_3d_world_node(world, world->root) != NULL, "the root is gone");
    sr_3d_world_destroy(world);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

// The most nodes a world can hold, and a place's handles as its generation wraps.
static void check_limits(void)
{
    countdown = INT32_MAX;
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    const uint32_t most = SR_3D_SCENE_MAX_CHUNKS * SR_3D_SCENE_CHUNK_NODES;
    expect(sr_3d_world_take_run(world, most) == SR_3D_SCENE_NONE, "more nodes than an index can name");
    expect(sr_3d_world_take_run(world, 0x10001) == SR_3D_SCENE_NONE, "a run longer than an index can name");
    expect(world->nodes.chunks_count == 1, "a refused run left nodes");
    expect(sr_3d_world_take_run(world, most - 1) == 1, "as many nodes as an index can name refused");
    expect(world->free_run == SR_3D_SCENE_NONE, "a full world with free nodes");
    expect(sr_3d_world_take_run(world, 1) == SR_3D_SCENE_NONE, "a node past the last index");
    const sr_3d_handle_t last = sr_3d_world_handle(world, most - 1);
    expect(sr_3d_world_node(world, last) == sr_3d_world_at(world, most - 1), "the last node's handle");
    sr_3d_world_destroy(world);

    world = sr_3d_world_create(NULL, scene_allocator);
    sr_3d_handle_t previous = SR_3D_HANDLE_NONE;
    for (uint32_t i = 0; i < 70000 && !failed; ++i)
    {
        const uint32_t index = sr_3d_world_take_run(world, 1);
        const sr_3d_handle_t handle = sr_3d_world_handle(world, index);
        expect(index == 1 && (handle >> 16) != 0 && handle != previous, "a place used again gives its last handle, or none");
        expect(sr_3d_world_node(world, previous) == NULL, "a place used again answers to its last handle");
        sr_3d_world_end_node(world, index);
        previous = handle;
    }
    expect(sr_3d_world_node(world, SR_3D_HANDLE_NONE) == NULL, "SR_3D_HANDLE_NONE gives a node");
    expect(sr_3d_world_node(world, 5) == NULL, "an index gives a node");
    expect(sr_3d_world_node(world, 0x1fffeu) == NULL, "a handle past the last node gives one");
    sr_3d_world_destroy(world);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

// A world from a scene, with each of its allocations failing in turn first.
static void check_create(void)
{
    static const sr_3d_fog_t fog = { { 1, 2, 3 }, 0, SR_FIXED_1 };
    static const sr_3d_scene_t scene = { .fog = &fog, .camera = SR_3D_SCENE_NONE, .clear = SR_3D_SCENE_CLEAR_COLOR, .background_color = { 4, 5, 6 } };
    sr_3d_world_t* world = NULL;
    for (int32_t allocation = 0; world == NULL && allocation < 10; ++allocation)
    {
        countdown = allocation;
        world = sr_3d_world_create(&scene, scene_allocator);
        expect(world != NULL || live_blocks == 0, "a world not created left memory allocated");
    }
    countdown = INT32_MAX;
    expect(world != NULL, "no world created");
    if (world == NULL) { return; }
    expect(world->fog == &fog && world->clear == SR_3D_SCENE_CLEAR_COLOR && world->background_color[2] == 6 && world->camera == SR_3D_HANDLE_NONE, "a world without its scene's settings");
    const sr_3d_world_node_t* root = sr_3d_world_node(world, world->root);
    expect(root != NULL && root->kind == SR_3D_SCENE_NODE_GROUP && root->parent == SR_3D_HANDLE_NONE && root->first_child == SR_3D_HANDLE_NONE
        && root->visible && root->alpha == 255 && root->placement.scale[2] == SR_FIXED_1, "a root other than a group at the identity");
    sr_3d_world_destroy(world);
    sr_3d_world_destroy(NULL);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

bool check_scene_storage(void)
{
    check_create();
    for (uint32_t seed = 1; seed <= 4; ++seed) { check_random_runs(seed); }
    check_limits();
    return !failed;
}
