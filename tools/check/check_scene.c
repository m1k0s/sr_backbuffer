// Part of the check driver (check.c): sr_3d_scene.h's storage of nodes, its tree, its nodes'
// world transforms, the camera and light a world is drawn with, the order it is drawn in, its
// picking and its animation, against plain models and what is drawn.
//
// Runs of nodes are internal to the library, so this file builds an implementation of its own to
// reach its static functions. Its public functions take other names here, as the driver links
// apps/shared's implementation too: one added to the library is renamed below.
#define sr_3d_world_create check_scene_world_create
#define sr_3d_world_destroy check_scene_world_destroy
#define sr_3d_world_node check_scene_world_node
#define sr_3d_world_instantiate check_scene_world_instantiate
#define sr_3d_world_node_add check_scene_world_node_add
#define sr_3d_world_node_remove check_scene_world_node_remove
#define sr_3d_world_node_reparent_with_args check_scene_world_node_reparent_with_args
#define sr_3d_world_node_reparent_to_bone_with_args check_scene_world_node_reparent_to_bone_with_args
#define sr_3d_world_instance_node check_scene_world_instance_node
#define sr_3d_world_node_find check_scene_world_node_find
#define sr_3d_world_node_next check_scene_world_node_next
#define sr_3d_world_node_transform check_scene_world_node_transform
#define sr_3d_world_advance check_scene_world_advance
#define sr_3d_world_node_play check_scene_world_node_play
#define sr_3d_world_node_animator check_scene_world_node_animator
#define sr_3d_world_node_unshare_material check_scene_world_node_unshare_material
#define sr_3d_world_node_material check_scene_world_node_material
#define sr_3d_world_node_unshare_light check_scene_world_node_unshare_light
#define sr_3d_world_node_unshare_camera check_scene_world_node_unshare_camera
#define sr_3d_world_node_particles check_scene_world_node_particles
#define sr_3d_world_node_burst check_scene_world_node_burst
#define sr_3d_world_draw_with_args check_scene_world_draw_with_args
#define sr_3d_world_lighting check_scene_world_lighting
#define sr_3d_world_node_sprite_instance check_scene_world_node_sprite_instance
#define sr_3d_world_pick check_scene_world_pick
#define sr_3d_prefab_node_find check_scene_prefab_node_find
#define SR_3D_SCENE_IMPLEMENTATION
#include "sr_3d_scene.h"
#include "check_scene.h"
#include "cube.h"
#include <stdio.h>
#include <stdlib.h>

#define MODEL_NODES 4096
#define MODEL_RUNS 256
#define MODEL_STALE 1024

// What the world should hold. A node's place is used from its run's being taken until the last of
// the run's nodes ends.
static struct
{
    uint32_t nodes_count;                           // How many the world's blocks have room for.
    bool used[MODEL_NODES];
    sr_3d_world_node_handle_t handles[MODEL_NODES]; // SR_3D_WORLD_NODE_NONE for a node that has ended.
    sr_3d_world_node_t* nodes[MODEL_NODES];         // Where each was when it was taken.
    struct { uint32_t first, count, live; } runs[MODEL_RUNS];
    uint32_t runs_count;
    sr_3d_world_node_handle_t stale[MODEL_STALE];   // The last handles whose nodes ended.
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
    if (!failed) { fprintf(stderr, "sr_3d_scene.h: %s\n", what); }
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
    expect(world->nodes.chunks_count * SR_3D_WORLD_CHUNK_NODES == model.nodes_count, "other than the nodes it needs");
    uint32_t free_run = world->free_run;
    for (uint32_t i = 0; i < model.nodes_count && !failed;)
    {
        if (model.used[i])
        {
            const sr_3d_world_node_handle_t handle = model.handles[i];
            if (handle != SR_3D_WORLD_NODE_NONE)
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
    expect(free_run == SR_3D_WORLD_NO_RUN, "a free run past the last");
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
        const sr_3d_world_node_handle_t handle = sr_3d_world_handle(world, i);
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
    while (nodes_count < expected + count) { nodes_count += SR_3D_WORLD_CHUNK_NODES; }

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
            expect(first == SR_3D_WORLD_NO_RUN, "a run taken though an allocation failed");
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
    while (model.handles[first + i] == SR_3D_WORLD_NODE_NONE) { i = (i + 1) % count; }
    model.stale[model.stale_count++ % MODEL_STALE] = model.handles[first + i];
    model.handles[first + i] = SR_3D_WORLD_NODE_NONE;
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
    model.nodes_count = SR_3D_WORLD_CHUNK_NODES;
    model_taken(world, world->root & 0xffff, 1);
    for (uint32_t step = 0; step < 3000 && !failed; ++step)
    {
        const uint32_t taking = (step / 500) % 2 == 0 ? 60 : 30;    // Percent.
        if (random_below(100) < taking && model.runs_count < MODEL_RUNS)
        {
            // Mostly a prefab's few nodes, at times more than a block.
            const uint32_t count = 1 + random_below(random_below(10) == 0 ? 3 * SR_3D_WORLD_CHUNK_NODES : 12);
            if (model.nodes_count + count + SR_3D_WORLD_CHUNK_NODES < MODEL_NODES) { take(world, count); }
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
    const uint32_t most = SR_3D_WORLD_MAX_CHUNKS * SR_3D_WORLD_CHUNK_NODES;
    expect(sr_3d_world_take_run(world, most) == SR_3D_WORLD_NO_RUN, "more nodes than an index can name");
    expect(sr_3d_world_take_run(world, 0x10001) == SR_3D_WORLD_NO_RUN, "a run longer than an index can name");
    expect(world->nodes.chunks_count == 1, "a refused run left nodes");
    expect(sr_3d_world_take_run(world, most - 1) == 1, "as many nodes as an index can name refused");
    expect(world->free_run == SR_3D_WORLD_NO_RUN, "a full world with free nodes");
    expect(sr_3d_world_take_run(world, 1) == SR_3D_WORLD_NO_RUN, "a node past the last index");
    const sr_3d_world_node_handle_t last = sr_3d_world_handle(world, most - 1);
    expect(sr_3d_world_node(world, last) == sr_3d_world_at(world, most - 1), "the last node's handle");
    sr_3d_world_destroy(world);

    world = sr_3d_world_create(NULL, scene_allocator);
    sr_3d_world_node_handle_t previous = SR_3D_WORLD_NODE_NONE;
    for (uint32_t i = 0; i < 70000 && !failed; ++i)
    {
        const uint32_t index = sr_3d_world_take_run(world, 1);
        const sr_3d_world_node_handle_t handle = sr_3d_world_handle(world, index);
        expect(index == 1 && (handle >> 16) != 0 && handle != previous, "a place used again gives its last handle, or none");
        expect(sr_3d_world_node(world, previous) == NULL, "a place used again answers to its last handle");
        sr_3d_world_end_node(world, index);
        previous = handle;
    }
    expect(sr_3d_world_node(world, SR_3D_WORLD_NODE_NONE) == NULL, "SR_3D_WORLD_NODE_NONE gives a node");
    expect(sr_3d_world_node(world, 5) == NULL, "an index gives a node");
    expect(sr_3d_world_node(world, 0x1fffeu) == NULL, "a handle past the last node gives one");
    sr_3d_world_destroy(world);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

// A world from a scene, with each of its allocations failing in turn first.
static void check_create(void)
{
    static const sr_3d_fog_t fog = { { 1, 2, 3 }, 0, SR_FIXED_1 };
    static const sr_3d_scene_t scene = { .fog = &fog, .clear = SR_3D_SCENE_CLEAR_COLOR, .background_color = { 4, 5, 6 } };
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
    expect(world->fog == &fog && world->clear == SR_3D_SCENE_CLEAR_COLOR && world->background_color[2] == 6 && world->camera == SR_3D_WORLD_NODE_NONE, "a world without its scene's settings");
    const sr_3d_world_node_t* root = sr_3d_world_node(world, world->root);
    expect(root != NULL && root->kind == SR_3D_NODE_KIND_GROUP && root->parent == SR_3D_WORLD_NODE_NONE && root->first_child == SR_3D_WORLD_NODE_NONE
        && root->visible && root->fade == 0 && root->placement.scale[2] == SR_FIXED_1, "a root other than a group at the identity");
    sr_3d_world_destroy(world);
    sr_3d_world_destroy(NULL);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

// The tree. The prefabs' nodes have a letter each as their ids, and so a walk is a string to
// compare: the letters in its order, '.' for an id of 0, which a new group's is. A prefab's node 0 is
// left 0, for its instance's group.

#define CHECK_NODE(id_, parent_, bone_, kind_, object_, flags_) \
    { .placement = { { (id_) * SR_FIXED_1, 0, 0 }, { 0, 0, 0, SR_3D_QUATERNION_ONE }, { SR_FIXED_1, SR_FIXED_1, 2 * SR_FIXED_1 } }, \
        .object = (object_), .id = (id_), .scope = 6, .parent = (parent_), .frame = 3, .bone = (bone_), .kind = (kind_), .flags = (flags_), .fade = 99 }
#define CHECK_GROUP(id_, parent_, flags_) CHECK_NODE(id_, parent_, 0, SR_3D_NODE_KIND_GROUP, 0, flags_)

// Never drawn, so a mesh needs no more than the bones that nodes hang from. Its range makes a
// translation's step 1/4096, as sr_fixed_t's. The second bone is at rest in the first frame, and
// in the second halves, turns 90 degrees about x and moves 1 along it.
static const int16_t tree_skin_frames[2 * 2 * SR_3D_SKIN_BONE_SIZE] =
{
    0, 0, 11585, 11585, 0, 4096, -2048, 3000,
    0, 0, 0, 16384, 0, 0, 0, 4096,
    0, 16384, 0, 0, 700, 0, 8192, 4096,
    11585, 0, 0, 11585, 4096, 0, 0, 2048,
};
static const sr_3d_skin_t tree_skin = { .frames = tree_skin_frames, .frames_count = 2, .bones_count = 2 };
static const sr_3d_mesh_t tree_mesh = { .positions_range_log2 = 3, .skin = &tree_skin };
static const sr_3d_sprite_t tree_sprite = { .layer = 1 };
static const sr_3d_node_camera_t tree_camera = { .fovy = 60 * SR_FIXED_1, .near = SR_FIXED_1, .far = 100 * SR_FIXED_1, .scope = SR_3D_NODE_SCOPE_ALL };

// An environment: a(s c), h(s) hidden, s. Each s is a spawn point, c the camera.
static const sr_3d_node_t level_nodes[] =
{
    [1] = CHECK_GROUP('a', 0, 0),
    CHECK_GROUP('s', 1, 0),
    CHECK_NODE('c', 1, 0, SR_3D_NODE_KIND_CAMERA, 0, 0),
    CHECK_GROUP('h', 0, SR_3D_NODE_HIDDEN),
    CHECK_GROUP('s', 4, 0),
    CHECK_GROUP('s', 0, 0),
};
static const sr_3d_prefab_t level = { .nodes = level_nodes, .cameras = &tree_camera, .nodes_count = 7, .cameras_count = 1 };
static const sr_3d_scene_t level_scene = { .environment = &level, .camera = 3 };

// A goblin: b(w) t, its w a slot on its second bone.
static const sr_3d_node_t goblin_nodes[] =
{
    [1] = CHECK_NODE('b', 0, 0, SR_3D_NODE_KIND_MESH, 0, 0),
    CHECK_NODE('w', 1, 1, SR_3D_NODE_KIND_GROUP, 0, SR_3D_NODE_ON_BONE),
    CHECK_GROUP('t', 0, SR_3D_NODE_UNPICKABLE),
};
static const sr_3d_mesh_t* const goblin_meshes[1] = { &tree_mesh };
static const sr_3d_prefab_t goblin_prefab = { .nodes = goblin_nodes, .meshes = goblin_meshes, .nodes_count = 4, .meshes_count = 1 };
static const sr_3d_node_t sword_nodes[] = { [1] = CHECK_GROUP('k', 0, 0) };
static const sr_3d_prefab_t sword_prefab = { .nodes = sword_nodes, .nodes_count = 2 };

static char letter(const sr_3d_world_t* world, sr_3d_world_node_handle_t handle)
{
    const sr_3d_world_node_t* node = sr_3d_world_node(world, handle);
    expect(node != NULL, "a link to a removed node");
    return node == NULL ? '?' : node->id == 0 ? '.' : (char)node->id;
}

// A subtree's walk, with or without what is hidden, against the letters it should give.
static void expect_walk(const sr_3d_world_t* world, sr_3d_world_node_handle_t within, bool hidden_too, const char* letters, const char* what)
{
    char walked[64] = { 0 };
    uint32_t count = 0;
    for (sr_3d_world_node_handle_t n = within; n != SR_3D_WORLD_NODE_NONE && count < sizeof(walked) - 1 && !failed;)
    {
        const bool shown = hidden_too || sr_3d_world_node(world, n)->visible;
        if (shown) { walked[count++] = letter(world, n); }
        n = sr_3d_world_node_next(world, within, n, !shown);
    }
    if (!failed && strcmp(walked, letters) != 0) { fprintf(stderr, "a walk gave %s, not %s\n", walked, letters); }
    expect(strcmp(walked, letters) == 0, what);
}

static sr_3d_world_node_handle_t instantiate_as(sr_3d_world_t* world, const sr_3d_prefab_t* prefab, sr_3d_world_node_handle_t parent, char id)
{
    const sr_3d_world_node_handle_t instance = sr_3d_world_instantiate(world, prefab, parent);
    expect(instance != SR_3D_WORLD_NODE_NONE, "a prefab not instantiated");
    if (!failed) { sr_3d_world_node(world, instance)->id = (uint32_t)id; }
    return instance;
}

static void check_tree(void)
{
    countdown = INT32_MAX;
    sr_3d_world_t* world = sr_3d_world_create(&level_scene, scene_allocator);
    const sr_3d_world_node_handle_t root = world->root;
    expect(world->camera != SR_3D_WORLD_NODE_NONE && world->camera == sr_3d_world_instance_node(world, root, 3), "a world's camera other than its scene's");

    // Each walk: every node, those not hidden, a subtree's alone, a node's children, up to the
    // root, and the nodes of one id.
    expect_walk(world, root, true, ".aschss", "a walk of every node");
    expect_walk(world, root, false, ".ascs", "a walk past a hidden subtree");
    expect_walk(world, sr_3d_world_instance_node(world, root, 1), true, "asc", "a walk that leaves its subtree");
    expect_walk(world, sr_3d_world_instance_node(world, root, 5), true, "s", "a walk of a node with no children");
    char letters[16] = { 0 };
    uint32_t count = 0;
    for (sr_3d_world_node_handle_t n = sr_3d_world_node(world, root)->first_child; n != SR_3D_WORLD_NODE_NONE && count < 15; n = sr_3d_world_node(world, n)->next_sibling) { letters[count++] = letter(world, n); }
    expect(strcmp(letters, "ahs") == 0, "the root's children");
    memset(letters, 0, sizeof(letters));
    count = 0;
    for (sr_3d_world_node_handle_t n = sr_3d_world_instance_node(world, root, 5); n != SR_3D_WORLD_NODE_NONE && count < 15; n = sr_3d_world_node(world, n)->parent) { letters[count++] = letter(world, n); }
    expect(strcmp(letters, "sh.") == 0, "a node's parents");
    count = 0;
    for (sr_3d_world_node_handle_t n = root; n != SR_3D_WORLD_NODE_NONE; n = sr_3d_world_node_next(world, root, n, false))
    {
        if (sr_3d_world_node(world, n)->id == 's') { ++count; }
    }
    expect(count == 3, "the nodes of one id");

    // Two instances, the last first under their parent, and one inside another.
    const uint32_t slot = sr_3d_prefab_node_find(&goblin_prefab, 'w');
    expect(slot == 2 && sr_3d_prefab_node_find(&level, 's') == 2, "a prefab's node found by its id");
    expect(sr_3d_prefab_node_find(&goblin_prefab, 'x') == 0 && sr_3d_prefab_node_find(&goblin_prefab, 0) == 0, "an id no node has found");
    const sr_3d_world_node_handle_t spawn = sr_3d_world_node_find(world, root, 's');
    expect(spawn == sr_3d_world_instance_node(world, root, 2), "other than the first node of an id");
    const sr_3d_world_node_handle_t one = instantiate_as(world, &goblin_prefab, spawn, '1');
    const sr_3d_world_node_handle_t two = instantiate_as(world, &goblin_prefab, spawn, '2');
    const sr_3d_world_node_handle_t hand = sr_3d_world_instance_node(world, one, slot);
    const sr_3d_world_node_handle_t other_hand = sr_3d_world_instance_node(world, two, slot);
    const sr_3d_world_node_handle_t sword = instantiate_as(world, &sword_prefab, hand, 'S');
    expect_walk(world, root, true, ".as2bwt1bwSktchss", "instances under a node, and one inside another");
    expect(hand != other_hand && letter(world, hand) == 'w' && letter(world, other_hand) == 'w', "one index gives two instances one node");
    expect(sr_3d_world_node(world, sr_3d_world_node(world, hand)->parent)->parent == one, "a node of the other instance");
    expect(sr_3d_world_node(world, sr_3d_world_node(world, other_hand)->parent)->parent == two, "a node of the other instance");
    expect(sr_3d_world_node_find(world, two, 'w') == other_hand, "a find in the other instance");
    expect(sr_3d_world_node_find(world, one, 'k') == SR_3D_WORLD_NODE_NONE && sr_3d_world_node_find(world, sword, 'k') != SR_3D_WORLD_NODE_NONE, "a find other than in its instance");
    expect(sr_3d_world_node_find(world, one, 0) == SR_3D_WORLD_NODE_NONE && sr_3d_world_instance_node(world, one, 0) == SR_3D_WORLD_NODE_NONE, "nothing looked for, and found");

    // What a node takes from its prefab, and what an added one starts with.
    const sr_3d_world_node_t* node = sr_3d_world_node(world, hand);
    expect(memcmp(&node->placement, &goblin_nodes[2].placement, sizeof(node->placement)) == 0 && node->scope == 6 && node->frame == 3 && node->fade == 99
        && node->bone == 1 && node->visible && node->pickable && node->kind == SR_3D_NODE_KIND_GROUP, "a node other than its prefab's");
    expect(!sr_3d_world_node(world, sr_3d_world_node_find(world, one, 't'))->pickable && sr_3d_world_node(world, node->parent)->object == &tree_mesh, "a node other than its prefab's");
    const sr_3d_world_node_handle_t added = sr_3d_world_node_add(world, SR_3D_NODE_KIND_SPRITE, &tree_sprite, hand);
    node = sr_3d_world_node(world, added);
    expect(node != NULL && node->object == &tree_sprite && node->kind == SR_3D_NODE_KIND_SPRITE && node->parent == hand && node->next_sibling == sword && node->id == 0 && node->bone == SR_3D_WORLD_NODE_NO_BONE
        && node->visible && node->pickable && node->fade == 0 && node->scope == SR_3D_NODE_SCOPE_ALL && node->placement.scale[1] == SR_FIXED_1, "an added node");

    // What is reparented first outlives the instance it was in: another instance, or a node of it.
    sr_3d_world_node(world, sword)->placement.position[1] = 7;
    sr_3d_world_node_reparent(world, sword, root);
    expect(sr_3d_world_node(world, sword)->placement.position[1] == 7, "a reparented node's placement changed");
    sr_3d_world_node_remove(world, one);
    expect_walk(world, root, true, ".Skas2bwtchss", "an instance removed, less what was reparented");
    expect(sr_3d_world_node(world, one) == NULL && sr_3d_world_node(world, hand) == NULL && sr_3d_world_node(world, added) == NULL, "a removed subtree's handles give nodes");
    sr_3d_world_node_remove(world, sr_3d_world_node_find(world, two, 't'));
    expect(sr_3d_world_instance_node(world, two, 3) == SR_3D_WORLD_NODE_NONE && sr_3d_world_node_find(world, two, 't') == SR_3D_WORLD_NODE_NONE, "a removed node found in its instance");
    sr_3d_world_node_reparent(world, other_hand, sword);
    expect(sr_3d_world_instance_node(world, two, slot) == other_hand && sr_3d_world_node(world, other_hand)->bone == SR_3D_WORLD_NODE_NO_BONE, "a reparented node isn't its instance's");
    const sr_3d_world_node_handle_t body = sr_3d_world_node_find(world, two, 'b');
    sr_3d_world_node_reparent_to_bone(world, other_hand, body, 0);
    expect(sr_3d_world_node(world, other_hand)->bone == 0 && sr_3d_world_node(world, other_hand)->parent == body, "a node reparented onto a bone");
    sr_3d_world_node_reparent(world, other_hand, sword);
    sr_3d_world_node_remove(world, two);
    expect_walk(world, root, true, ".Swkaschss", "a node that outlives its instance");
    // Its instance's places wait for it.
    const sr_3d_world_node_handle_t three = instantiate_as(world, &goblin_prefab, root, '3');
    expect((three & 0xffff) != (two & 0xffff) && letter(world, other_hand) == 'w', "a live node's run used again");
    sr_3d_world_node_remove(world, other_hand);
    sr_3d_world_node_remove(world, three);

    // Removing while walking: every s and what is under it, one of them the last node.
    instantiate_as(world, &goblin_prefab, spawn, '4');
    for (sr_3d_world_node_handle_t n = root; n != SR_3D_WORLD_NODE_NONE;)
    {
        const bool removing = sr_3d_world_node(world, n)->id == 's';
        const sr_3d_world_node_handle_t next = sr_3d_world_node_next(world, root, n, removing);
        if (removing) { sr_3d_world_node_remove(world, n); }
        n = next;
    }
    expect_walk(world, root, true, ".Skach", "nodes removed while walking");
    sr_3d_world_destroy(world);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

// Instantiating and adding with each allocation failing in turn, which changes nothing.
static void check_tree_failures(void)
{
    static sr_3d_node_t many_nodes[3 * SR_3D_WORLD_CHUNK_NODES + 1];
    const sr_3d_prefab_t many = { .nodes = many_nodes, .nodes_count = 3 * SR_3D_WORLD_CHUNK_NODES + 1 };
    for (uint32_t i = 1; i < many.nodes_count; ++i)
    {
        many_nodes[i] = goblin_nodes[3];
        many_nodes[i].parent = (uint16_t)(i - 1);
    }
    countdown = INT32_MAX;
    sr_3d_world_t* world = sr_3d_world_create(&level_scene, scene_allocator);
    static sr_3d_world_node_t before[SR_3D_WORLD_CHUNK_NODES];
    for (uint32_t adding = 0; adding < 2; ++adding)
    {
        // An add allocates only once no node is free.
        while (adding == 1 && world->free_run != SR_3D_WORLD_NO_RUN) { sr_3d_world_node_add(world, SR_3D_NODE_KIND_GROUP, NULL, world->root); }
        sr_3d_world_node_handle_t made = SR_3D_WORLD_NODE_NONE;
        int32_t failures = 0;
        for (; made == SR_3D_WORLD_NODE_NONE && failures < 10; ++failures)
        {
            const sr_3d_world_t world_before = *world;
            const int32_t blocks = live_blocks;
            memcpy(before, world->nodes.chunks[0], sizeof(before));
            countdown = failures;
            made = adding == 1 ? sr_3d_world_node_add(world, SR_3D_NODE_KIND_GROUP, NULL, world->root) : sr_3d_world_instantiate(world, &many, world->root);
            countdown = INT32_MAX;
            if (made != SR_3D_WORLD_NODE_NONE) { break; }
            expect(blocks == live_blocks && memcmp(&world_before, world, sizeof(*world)) == 0 && memcmp(before, world->nodes.chunks[0], sizeof(before)) == 0, "a failed instantiate or add changed the world");
        }
        expect(made != SR_3D_WORLD_NODE_NONE && failures > 0, "no allocation failed");
        if (adding == 0 && !failed)
        {
            const sr_3d_world_node_handle_t last = sr_3d_world_instance_node(world, made, many.nodes_count - 1u);
            expect(sr_3d_world_node(world, last) != NULL && sr_3d_world_node_next(world, made, last, false) == SR_3D_WORLD_NODE_NONE, "an instance across blocks");
            sr_3d_world_node_remove(world, made);
            expect_walk(world, world->root, true, ".aschss", "a deep instance removed");
        }
    }
    sr_3d_world_destroy(world);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

static void place(sr_3d_world_t* world, sr_3d_world_node_handle_t handle, const float position[3], float degrees_z, const float scale[3])
{
    sr_3d_placement_t* placement = &sr_3d_world_node(world, handle)->placement;
    for (uint32_t i = 0; i < 3; ++i)
    {
        placement->position[i] = SR_FLOAT_TO_FIXED(position[i]);
        placement->scale[i] = SR_FLOAT_TO_FIXED(scale[i]);
    }
    sr_3d_quaternion_rotation(&placement->rotation, SR_FLOAT_TO_FIXED(degrees_z), 0, 0, SR_FIXED_1);
}

// A node's transform, by the pass and by sr_3d_world_node_transform(), against one worked out on
// paper: m's rows, each followed by its entry of t. A few steps of sr_fixed_t are for rounding.
static void expect_transform(sr_3d_world_t* world, sr_3d_world_node_handle_t handle, const float right[3][4], const char* what)
{
    sr_3d_transform_t transform;
    sr_3d_world_node_transform(world, handle, &transform);
    sr_3d_world_place_nodes(world);
    expect(memcmp(&transform, &sr_3d_world_node(world, handle)->world, sizeof(transform)) == 0, "a node's transform other than the pass's");
    for (uint32_t row = 0; row < 3; ++row)
    {
        for (uint32_t column = 0; column < 4; ++column)
        {
            const sr_fixed_t entry = column < 3 ? transform.m[row][column] : transform.t[row];
            const sr_fixed_t off = entry - SR_FLOAT_TO_FIXED(right[row][column]);
            expect(off >= -4 && off <= 4, what);
        }
    }
}

static void check_transforms(void)
{
    static const float ones[3] = { 1, 1, 1 };
    countdown = INT32_MAX;
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    const sr_3d_world_node_handle_t root = world->root;

    // A child turned within a parent whose scale isn't uniform, which shears it: no placement
    // gives the same. The root's own placement moves both.
    const sr_3d_world_node_handle_t outer = sr_3d_world_node_add(world, SR_3D_NODE_KIND_GROUP, NULL, root);
    const sr_3d_world_node_handle_t inner = sr_3d_world_node_add(world, SR_3D_NODE_KIND_GROUP, NULL, outer);
    place(world, root, (const float[3]) { 0, 0, 7 }, 0, ones);
    place(world, outer, (const float[3]) { 10, 0, 0 }, 90, (const float[3]) { 2, 1, 3 });
    place(world, inner, (const float[3]) { 1, 1, 0 }, 45, (const float[3]) { 1, 2, 1 });
    expect_transform(world, root, (const float[3][4]) { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 7 } }, "the root's transform");
    expect_transform(world, outer, (const float[3][4]) { { 0, -1, 0, 10 }, { 2, 0, 0, 0 }, { 0, 0, 3, 7 } }, "a node's transform");
    static const float sheared[3][4] = { { -0.70711f, -1.41421f, 0, 9 }, { 1.41421f, -2.82843f, 0, 2 }, { 0, 0, 3, 7 } };
    expect_transform(world, inner, sheared, "a transform under a rotation and a non-uniform scale");

    // The pass leaves a subtree neither visible nor pickable as it was. Asked for, its nodes' are as
    // they are now. One hidden but pickable is placed, at alpha 0.
    sr_3d_world_node(world, outer)->visible = false;
    sr_3d_world_node(world, outer)->pickable = false;
    sr_3d_world_node(world, root)->placement.position[2] = 0;
    sr_3d_world_node(world, inner)->placement.position[0] = 0;
    const sr_3d_transform_t before = sr_3d_world_node(world, inner)->world;
    sr_3d_world_place_nodes(world);
    expect(memcmp(&before, &sr_3d_world_node(world, inner)->world, sizeof(before)) == 0 && sr_3d_world_node(world, root)->world.t[2] == 0, "the pass went into a subtree neither visible nor pickable");
    sr_3d_transform_t hidden;
    sr_3d_world_node_transform(world, inner, &hidden);
    expect(hidden.t[2] == 0 && hidden.t[0] == before.t[0] && hidden.t[1] == 0, "a hidden node's transform");
    sr_3d_world_node(world, outer)->pickable = true;
    sr_3d_world_place_nodes(world);
    expect(memcmp(&hidden, &sr_3d_world_node(world, inner)->world, sizeof(hidden)) == 0 && sr_3d_world_node(world, inner)->drawn_alpha == 0, "the pass left out a hidden subtree that is pickable");

    // A sword in a hand, on a bone of a body whose scale isn't uniform, in each of two poses, then
    // with the hand off the bone.
    const sr_3d_world_node_handle_t goblin = sr_3d_world_instantiate(world, &goblin_prefab, root);
    const sr_3d_world_node_handle_t body = sr_3d_world_instance_node(world, goblin, 1);
    const sr_3d_world_node_handle_t hand = sr_3d_world_instance_node(world, goblin, 2);
    const sr_3d_world_node_handle_t sword = sr_3d_world_node_add(world, SR_3D_NODE_KIND_GROUP, NULL, hand);
    place(world, body, (const float[3]) { 5, 0, 0 }, 0, (const float[3]) { 1, 2, 1 });
    place(world, hand, (const float[3]) { 0, 2, 2 }, 0, ones);
    place(world, sword, (const float[3]) { 1, 0, 0 }, 0, ones);
    static const float at_rest[3][4] = { { 1, 0, 0, 6 }, { 0, 2, 0, 4 }, { 0, 0, 1, 2 } };
    expect_transform(world, sword, at_rest, "a transform on a bone at rest");
    sr_3d_world_node(world, body)->pose.frame = 1;
    sr_3d_world_node(world, body)->pose.next_frame = 1;
    expect_transform(world, sword, (const float[3][4]) { { 0.5f, 0, 0, 6.5f }, { 0, 0, -1, -2 }, { 0, 0.5f, 0, 1 } }, "a transform on a posed bone");
    sr_3d_world_node_reparent(world, hand, body);
    expect_transform(world, sword, at_rest, "a transform off its bone");
    sr_3d_world_destroy(world);
}

// Reparents a node in place, and expects its transform as it was but for rounding: a few steps.
static void expect_in_place(sr_3d_world_t* world, sr_3d_world_node_handle_t node, sr_3d_world_node_handle_t parent, bool to_bone, uint32_t bone, const char* what)
{
    sr_3d_transform_t before, after;
    sr_3d_world_node_transform(world, node, &before);
    if (to_bone) { sr_3d_world_node_reparent_to_bone(world, node, parent, bone, .in_place = true); }
    else { sr_3d_world_node_reparent(world, node, parent, .in_place = true); }
    expect(sr_3d_world_node(world, node)->parent == parent, "a node reparented in place under another");
    sr_3d_world_node_transform(world, node, &after);
    for (uint32_t i = 0; i < 12; ++i)
    {
        const sr_fixed_t off = i < 9 ? after.m[i / 3][i % 3] - before.m[i / 3][i % 3] : after.t[i - 9] - before.t[i - 9];
        expect(off >= -8 && off <= 8, what);
    }
}

// Nodes that stay where they are as they change parent.
static void check_in_place(void)
{
    static const float ones[3] = { 1, 1, 1 };
    countdown = INT32_MAX;
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    const sr_3d_world_node_handle_t root = world->root;
    const sr_3d_world_node_handle_t big = sr_3d_world_node_add(world, SR_3D_NODE_KIND_GROUP, NULL, root);
    const sr_3d_world_node_handle_t small = sr_3d_world_node_add(world, SR_3D_NODE_KIND_GROUP, NULL, big);
    const sr_3d_world_node_handle_t node = sr_3d_world_node_add(world, SR_3D_NODE_KIND_GROUP, NULL, small);
    place(world, root, (const float[3]) { 0, 0, 7 }, 0, ones);
    place(world, big, (const float[3]) { 10, -3, 0 }, 70, (const float[3]) { 3, 3, 3 });
    place(world, small, (const float[3]) { 1, 1, 0 }, 200, (const float[3]) { 0.25f, 0.25f, 0.25f });
    place(world, node, (const float[3]) { 1, 2, 3 }, 45, (const float[3]) { 0.02f, 1, 2 });
    expect_in_place(world, node, root, false, 0, "a node out of its parents");
    expect_in_place(world, node, small, false, 0, "a node into them");
    expect_in_place(world, node, big, false, 0, "a node up one");

    // Already there, or between two spaces alike, it is exactly as it was.
    const sr_3d_world_node_handle_t same = sr_3d_world_node_add(world, SR_3D_NODE_KIND_GROUP, NULL, big);
    const sr_3d_placement_t kept = sr_3d_world_node(world, node)->placement;
    sr_3d_world_node_reparent(world, node, big, .in_place = true);
    sr_3d_world_node_reparent(world, node, same, .in_place = true);
    expect(memcmp(&kept, &sr_3d_world_node(world, node)->placement, sizeof(kept)) == 0, "a node reparented to the same space");

    // Every half turn, where a rotation's w is 0, about axes that aren't the world's, and a mirror.
    for (int32_t i = 0; i < 64 && !failed; ++i)
    {
        sr_3d_world_node_t* turning = sr_3d_world_node(world, node);
        sr_3d_quaternion_rotation(&turning->placement.rotation, SR_INT32_TO_FIXED(i % 4 * 90), (i / 4 % 4) * SR_FIXED_1, (i / 16 - 1) * SR_FIXED_1, SR_FIXED_1 / 2);
        for (uint32_t k = 0; k < 3; ++k) { turning->placement.scale[k] = (i & 1) != 0 && k == (uint32_t)i % 3 ? -SR_FIXED_1 : SR_FIXED_1; }
        expect_in_place(world, node, (i & 1) != 0 ? root : small, false, 0, "a node turned or mirrored");
    }

    // A parent that stretches a node along its own axes: a placement still holds it.
    place(world, big, (const float[3]) { 10, -3, 0 }, 0, (const float[3]) { 2, 1, 0.5f });
    place(world, small, (const float[3]) { 1, 1, 0 }, 0, (const float[3]) { 1, 4, 1 });
    sr_3d_world_node_reparent(world, node, small);
    place(world, node, (const float[3]) { 1, 2, 3 }, 0, ones);
    expect_in_place(world, node, root, false, 0, "a stretched node");

    // Turned as well, it is sheared: its position holds, and it keeps its x axis.
    sr_3d_world_node_reparent(world, node, small);
    place(world, node, (const float[3]) { 1, 2, 3 }, 30, ones);
    sr_3d_transform_t before, after;
    sr_3d_world_node_transform(world, node, &before);
    sr_3d_world_node_reparent(world, node, root, .in_place = true);
    sr_3d_world_node_transform(world, node, &after);
    for (uint32_t k = 0; k < 3; ++k) { expect(abs(after.t[k] - before.t[k]) <= 8 && abs(after.m[k][0] - before.m[k][0]) <= 8, "a sheared node"); }

    // Off a posed bone and back on to it, and on to another.
    const sr_3d_world_node_handle_t goblin = sr_3d_world_instantiate(world, &goblin_prefab, root);
    const sr_3d_world_node_handle_t body = sr_3d_world_instance_node(world, goblin, 1);
    place(world, body, (const float[3]) { 5, 0, 0 }, 20, (const float[3]) { 2, 2, 2 });
    sr_3d_world_node(world, body)->pose.frame = 1;
    sr_3d_world_node(world, body)->pose.next_frame = 1;
    place(world, node, (const float[3]) { 1, 2, 3 }, 30, (const float[3]) { 0.02f, 0.02f, 0.2f });
    expect_in_place(world, node, body, true, 1, "a node on to a bone");
    expect(sr_3d_world_node(world, node)->bone == 1, "a node on another bone");
    expect_in_place(world, node, body, true, 0, "a node from one bone to another");
    expect_in_place(world, node, root, false, 0, "a node off a bone");

    // Out of a parent shrunk to nothing its position holds, and it stays as small as it can.
    place(world, big, (const float[3]) { 1, 2, 3 }, 0, (const float[3]) { 0.01f, 0.01f, 0.01f });
    place(world, small, ones, 0, (const float[3]) { 0.01f, 0.01f, 0.01f });
    sr_3d_world_node_reparent(world, node, small);
    expect_in_place(world, node, root, false, 0, "a node out of one with no size");

    // Under one it keeps its placement.
    place(world, big, ones, 0, (const float[3]) { 0.001f, 0.001f, 0.001f });
    place(world, small, ones, 0, (const float[3]) { 0.001f, 0.001f, 0.001f });
    const sr_3d_placement_t last = sr_3d_world_node(world, node)->placement;
    sr_3d_world_node_reparent(world, node, small, .in_place = true);
    expect(memcmp(&last, &sr_3d_world_node(world, node)->placement, sizeof(last)) == 0, "a node under one with no size");
    sr_3d_world_destroy(world);
}

static void expect_near(const sr_fixed_t* values, const float* right, uint32_t count, const char* what)
{
    for (uint32_t i = 0; i < count; ++i)
    {
        const sr_fixed_t off = values[i] - SR_FLOAT_TO_FIXED(right[i]);
        expect(off >= -8 && off <= 8, what);
    }
}

// The lights of the last draw for a sphere of radius 1 at x on the x axis, for every scope.
static sr_3d_lighting_t lit_at(const sr_3d_world_t* world, float x)
{
    const sr_fixed_t center[3] = { SR_FLOAT_TO_FIXED(x), 0, 0 };
    sr_3d_lighting_t lighting;
    memset(&lighting, 0xa5, sizeof(lighting));
    sr_3d_world_lighting(world, center, SR_FIXED_1, SR_3D_NODE_SCOPE_ALL, &lighting);
    return lighting;
}

// Whether a lighting has just these reds, in order, each light after them being off.
static bool lit_red(const sr_3d_lighting_t* lighting, const float* reds, uint32_t count)
{
    bool same = true;
    for (uint32_t i = 0; i < SR_3D_MAX_LIGHTS; ++i)
    {
        const sr_fixed_t off = lighting->lights[i].color.r - (i < count ? SR_FLOAT_TO_FIXED(reds[i]) : 0);
        same = same && off >= -8 && off <= 8;
    }
    return same;
}

// Which lights a world lights something with (sr_3d_world_lighting()).
static void check_lighting(void)
{
    // Every light fades as 1 / (1 + d * d), but the directional ones.
    static const sr_3d_node_light_t ambients[2] =
    {
        { .color = { SR_FIXED_1 / 8, 0, 0 }, .type = SR_3D_NODE_LIGHT_AMBIENT },
        { .color = { SR_FIXED_1 / 4, SR_FIXED_1 / 2, 0 }, .type = SR_3D_NODE_LIGHT_AMBIENT },
    };
    static const sr_3d_node_light_t suns[2] = { { .color = { 7 * SR_FIXED_1, 0, 0 }, .type = SR_3D_NODE_LIGHT_DIRECTIONAL }, { .color = { 6 * SR_FIXED_1, 0, 0 }, .type = SR_3D_NODE_LIGHT_DIRECTIONAL } };
    static const sr_3d_node_light_t off = { .type = SR_3D_NODE_LIGHT_DIRECTIONAL };
    static const sr_3d_node_light_t lamp = { .color = { SR_FIXED_1, 0, 0 }, .attenuation = { SR_FIXED_1, 0, SR_FIXED_1 }, .type = SR_3D_NODE_LIGHT_OMNI };
    static const sr_3d_node_light_t torch = { .color = { 2 * SR_FIXED_1, 0, 0 }, .spot_angle = SR_INT32_TO_FIXED(30), .type = SR_3D_NODE_LIGHT_SPOT };
    static const float ones[3] = { 1, 1, 1 };
    countdown = INT32_MAX;
    sr_backbuffer_t* pixmap = sr_pixmap_create(16, 16, NULL, scene_allocator, scene_allocator);
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    sr_3d_camera_t camera;
    memset(&camera, 0, sizeof(camera));
    sr_3d_transform_identity(&camera.transform);
    sr_3d_orthographic_init(&camera.projection, SR_INT32_TO_FIXED(10), SR_INT32_TO_FIXED(10), SR_FIXED_1, SR_INT32_TO_FIXED(100));
    camera.half_width = camera.half_height = SR_INT32_TO_FIXED(8);

    // Ambient lights add up, a black one takes no place, and the directional ones come first though
    // the lamps are made before them.
    sr_3d_world_node_handle_t lamps[6];
    lamps[0] = sr_3d_world_node_add(world, SR_3D_NODE_KIND_LIGHT, &lamp, world->root);
    const sr_3d_world_node_handle_t beam = sr_3d_world_node_add(world, SR_3D_NODE_KIND_LIGHT, &torch, world->root);
    for (uint32_t i = 0; i < 2; ++i) { sr_3d_world_node_add(world, SR_3D_NODE_KIND_LIGHT, &ambients[i], world->root); }
    sr_3d_world_node_add(world, SR_3D_NODE_KIND_LIGHT, &off, world->root);
    sr_3d_world_node_handle_t sun[2];
    for (uint32_t i = 0; i < 2; ++i) { sun[i] = sr_3d_world_node_add(world, SR_3D_NODE_KIND_LIGHT, &suns[i], world->root); }
    sr_3d_lighting_t lighting = lit_at(world, 0);
    expect(lighting.ambient.r == 0 && lit_red(&lighting, NULL, 0), "lights before the first draw");
    // The beam is at x = 10, shining down.
    sr_3d_quaternion_rotation(&sr_3d_world_node(world, beam)->placement.rotation, SR_INT32_TO_FIXED(-90), SR_FIXED_1, 0, 0);
    sr_3d_world_node(world, beam)->placement.position[0] = 10 * SR_FIXED_1;
    sr_3d_world_node(world, beam)->placement.position[1] = 10 * SR_FIXED_1;
    sr_3d_world_draw(world, pixmap, NULL, .camera = &camera);
    lighting = lit_at(world, 0);
    expect(lighting.ambient.r == 3 * SR_FIXED_1 / 8 && lighting.ambient.g == SR_FIXED_1 / 2 && lighting.ambient.b == 0, "ambient lights add up");
    expect(lit_red(&lighting, (const float[]) { 7, 6, 1 }, 3) && lighting.lights[2].type == SR_3D_LIGHT_OMNI, "directional lights, then a lamp");
    // At y = 0 its edge is 5.8 from its axis, so a sphere of radius 1 touches it from 6.9.
    lighting = lit_at(world, 10);
    expect(lit_red(&lighting, (const float[]) { 7, 6, 1, 2 }, 4) && lighting.lights[3].type == SR_3D_LIGHT_SPOT
        && abs(lighting.lights[3].transform.m[1][2] - SR_FIXED_1) < 16, "a sphere in a spot light");
    lighting = lit_at(world, 16.5f);
    expect(lit_red(&lighting, (const float[]) { 7, 6, 2 }, 3) || lit_red(&lighting, (const float[]) { 7, 6, 1, 2 }, 4), "a sphere across a spot light's edge");
    lighting = lit_at(world, 17.5f);
    expect(lighting.lights[2].type != SR_3D_LIGHT_SPOT && lighting.lights[3].type != SR_3D_LIGHT_SPOT, "a sphere outside a spot light");
    lighting = lit_at(world, 1000);
    expect(lit_red(&lighting, (const float[]) { 7, 6 }, 2), "a lamp out of reach");

    // Six lamps in a row, 1.5 apart, and room for four: those left out are the furthest, and as a
    // sphere passes, no light changes by much from step to step.
    for (uint32_t i = 0; i < 2; ++i) { sr_3d_world_node(world, sun[i])->visible = false; }
    sr_3d_world_node(world, beam)->visible = false;
    for (uint32_t i = 1; i < 6; ++i) { lamps[i] = sr_3d_world_node_add(world, SR_3D_NODE_KIND_LIGHT, &lamp, world->root); }
    for (uint32_t i = 0; i < 6; ++i) { place(world, lamps[i], (const float[3]) { 1.5f * (float)i, 0, 0 }, 0, ones); }
    sr_3d_world_draw(world, pixmap, NULL, .camera = &camera);
    sr_fixed_t before[6] = { 0 };
    bool smooth = true, all_dark = false;
    sr_fixed_t least = SR_FIXED_1;
    for (int32_t step = -400; step < 1200; ++step)
    {
        const sr_fixed_t center[3] = { step * (SR_FIXED_1 / 100), 0, 0 };
        sr_3d_world_lighting(world, center, SR_FIXED_1, SR_3D_NODE_SCOPE_ALL, &lighting);
        sr_fixed_t now[6] = { 0 };
        sr_fixed_t brightest = 0;
        for (uint32_t k = 0; k < SR_3D_MAX_LIGHTS; ++k)
        {
            if (lighting.lights[k].color.r == 0) { continue; }
            const int32_t which = (lighting.lights[k].transform.t[0] * 2 + SR_FIXED_1) / (3 * SR_FIXED_1);
            now[which] = lighting.lights[k].color.r;
            if (now[which] > brightest) { brightest = now[which]; }
        }
        for (uint32_t i = 0; i < 6; ++i)
        {
            if (step > -400 && abs(now[i] - before[i]) > SR_FIXED_1 / 8) { smooth = false; }
            before[i] = now[i];
        }
        all_dark = all_dark || brightest == 0;
        if (brightest < least) { least = brightest; }
    }
    expect(smooth, "a light appears or disappears at once");
    expect(!all_dark && least == SR_FIXED_1, "the nearest lamp is dimmed");

    // All in one place tie: each is dimmed to black, whichever is kept. One less than there is room for isn't.
    for (uint32_t i = 0; i < 6; ++i) { place(world, lamps[i], (const float[3]) { 0, 0, 0 }, 0, ones); }
    sr_3d_world_draw(world, pixmap, NULL, .camera = &camera);
    lighting = lit_at(world, 0);
    expect(lit_red(&lighting, NULL, 0), "lamps that tie");
    for (uint32_t i = 0; i < 2; ++i) { sr_3d_world_node(world, lamps[i])->visible = false; }
    lighting = lit_at(world, 0);
    expect(lit_red(&lighting, (const float[]) { 1, 1, 1, 1 }, 4), "as many lamps as there is room for");
    sr_3d_world_destroy(world);
    sr_backbuffer_destroy(pixmap);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

// The camera and lights a world is drawn with, with nothing in it to draw: the pixels are for
// test_scene_graph (apps/demo/tests_scene_graph.c).
static void check_draw(void)
{
    static const float ones[3] = { 1, 1, 1 };
    static const sr_3d_node_camera_t orthographic = { .fovy = 10 * SR_FIXED_1, .near = SR_FIXED_1, .far = 100 * SR_FIXED_1, .scope = 2, .type = SR_3D_PROJECTION_ORTHOGRAPHIC };
    static const sr_3d_node_light_t lights[3] =
    {
        { .color = { SR_FIXED_1, 0, 0 }, .scope = 1, .type = SR_3D_NODE_LIGHT_DIRECTIONAL },
        { .color = { 0, SR_FIXED_1, 0 }, .scope = 2, .type = SR_3D_NODE_LIGHT_OMNI },
        { .color = { 0, 0, SR_FIXED_1 }, .scope = 3, .type = SR_3D_NODE_LIGHT_DIRECTIONAL },
    };
    countdown = INT32_MAX;
    sr_backbuffer_t* pixmap = sr_pixmap_create(32, 16, NULL, scene_allocator, scene_allocator);
    sr_clear(pixmap, SR_PIXEL_BLACK);
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    const sr_3d_world_node_handle_t outer = sr_3d_world_node_add(world, SR_3D_NODE_KIND_GROUP, NULL, world->root);
    const sr_3d_world_node_handle_t camera = sr_3d_world_node_add(world, SR_3D_NODE_KIND_CAMERA, &orthographic, outer);
    world->camera = camera;

    // With no clear and no light: black, and the pixels left. The camera is turned within a scale
    // that isn't uniform and mirrors x, so it looks along a sheared axis, but its own are at right
    // angles, unit length and right-handed, x being y cross z.
    place(world, outer, (const float[3]) { 3, 0, 0 }, 90, (const float[3]) { -2, 1, 4 });
    place(world, camera, (const float[3]) { 1, 1, 1 }, 0, (const float[3]) { 1, 1, 3 });
    sr_3d_world_draw(world, pixmap, NULL);
    const sr_3d_camera_t* drawn = &world->drawn_camera;
    expect_near(&drawn->transform.m[0][0], (const float[9]) { 0, -1, 0, 1, 0, 0, 0, 0, 1 }, 9, "a camera's axes under a mirroring scale");
    expect_near(drawn->transform.t, (const float[3]) { 2, -2, 4 }, 3, "where a camera is");
    expect(drawn->projection.type == SR_3D_PROJECTION_ORTHOGRAPHIC && drawn->projection.x_scale == 10 * SR_FIXED_1 && drawn->projection.y_scale == 5 * SR_FIXED_1
        && drawn->half_width == 16 * SR_FIXED_1 && drawn->half_height == 8 * SR_FIXED_1, "an orthographic camera's projection");
    sr_3d_lighting_t lighting = lit_at(world, 0);
    expect(lighting.lights[0].color.r == 0 && lighting.lights[0].color.g == 0 && lighting.lights[0].color.b == 0, "a light with none in the world");
    const sr_pixel_t* pixels = (const sr_pixel_t*)pixmap->buffer;
    expect(pixels[0] == SR_PIXEL_BLACK, "a clear not asked for");

    // Lights of the camera's scope alone: not the first, and the directional one before the omni one.
    // Hidden, there are none, though the camera is hidden too and still drawn through.
    sr_3d_world_node_handle_t added[3];
    for (uint32_t i = 0; i < 3; ++i) { added[i] = sr_3d_world_node_add(world, SR_3D_NODE_KIND_LIGHT, &lights[i], outer); }
    world->clear = SR_3D_SCENE_CLEAR_COLOR;
    world->background_color[0] = 255;
    sr_3d_world_draw(world, pixmap, NULL);
    lighting = lit_at(world, 0);
    expect(lighting.lights[0].color.b == SR_FIXED_1 && lighting.lights[1].color.g == SR_FIXED_1 && lighting.lights[2].color.r == 0, "the lights of the camera's scope");
    expect(memcmp(&lighting.lights[0].transform, &sr_3d_world_node(world, added[2])->world, sizeof(sr_3d_transform_t)) == 0, "where the light is");
    expect(pixels[0] == SR_PIXEL_RED && pixels[31] == SR_PIXEL_RED, "the colour cleared to");
    sr_3d_world_node(world, outer)->visible = false;
    sr_3d_world_node(world, camera)->placement.position[2] = 2 * SR_FIXED_1;
    sr_3d_world_draw(world, pixmap, NULL);
    lighting = lit_at(world, 0);
    expect(lighting.lights[0].color.b == 0 && lighting.lights[1].color.g == 0, "a hidden light lights");
    expect_near(world->drawn_camera.transform.t, (const float[3]) { 2, -2, 8 }, 3, "where a hidden camera is");
    // Not pickable either, the camera isn't placed, and is still drawn through from where it is.
    sr_3d_world_node(world, outer)->pickable = false;
    sr_3d_world_node(world, camera)->placement.position[2] = SR_FIXED_1;
    sr_3d_world_draw(world, pixmap, NULL);
    expect_near(world->drawn_camera.transform.t, (const float[3]) { 2, -2, 4 }, 3, "where a camera that isn't placed is");
    sr_3d_world_node(world, outer)->pickable = true;

    // A camera of the caller's own draws every scope, so every light lights.
    sr_3d_world_node(world, outer)->visible = true;
    sr_3d_camera_t own = world->drawn_camera;
    place(world, outer, (const float[3]) { 0, 0, 0 }, 0, ones);
    own.transform.t[0] = 77;
    sr_3d_world_draw(world, pixmap, NULL, .camera = &own);
    lighting = lit_at(world, 0);
    expect(world->drawn_camera.transform.t[0] == 77 && lighting.lights[0].color.r == SR_FIXED_1 && lighting.lights[1].color.b == SR_FIXED_1, "the caller's camera");
    sr_3d_world_destroy(world);
    sr_backbuffer_destroy(pixmap);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

// A node with no more than what it holds against one with every field given, and so for a camera
// and a light: the same live nodes, and the same pixels.
static void check_defaults(void)
{
    enum { WIDTH = 48, HEIGHT = 32, GROUP = 0, MESH, CAMERA, LIGHT, NODES };
#define PLACED_AT(z) { { 0, 0, z }, { 0, 0, 0, SR_3D_QUATERNION_ONE }, { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 } }
    static const sr_3d_node_t nodes[2][NODES] =
    {
        {
            [MESH] = { .object = 1, .kind = SR_3D_NODE_KIND_MESH },
            [CAMERA] = { .placement.position[2] = 4 * SR_FIXED_1, .kind = SR_3D_NODE_KIND_CAMERA },
            [LIGHT] = { .kind = SR_3D_NODE_KIND_LIGHT },
        },
        {
            [MESH] = { .placement = PLACED_AT(0), .object = 1, .scope = SR_3D_NODE_SCOPE_ALL, .parent = GROUP, .kind = SR_3D_NODE_KIND_MESH },
            [CAMERA] = { .placement = PLACED_AT(4 * SR_FIXED_1), .scope = SR_3D_NODE_SCOPE_ALL, .parent = GROUP, .kind = SR_3D_NODE_KIND_CAMERA },
            [LIGHT] = { .placement = PLACED_AT(0), .scope = SR_3D_NODE_SCOPE_ALL, .parent = GROUP, .kind = SR_3D_NODE_KIND_LIGHT },
        },
    };
#undef PLACED_AT
    static const sr_3d_node_camera_t lenses[2] =
    {
        { .fovy = 60 * SR_FIXED_1, .near = SR_FIXED_1, .far = 100 * SR_FIXED_1 },
        { .fovy = 60 * SR_FIXED_1, .near = SR_FIXED_1, .far = 100 * SR_FIXED_1, .scope = SR_3D_NODE_SCOPE_ALL },
    };
    static const sr_3d_node_light_t lights[2] =
    {
        { .color = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 }, .type = SR_3D_NODE_LIGHT_DIRECTIONAL },
        { .color = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 }, .scope = SR_3D_NODE_SCOPE_ALL, .type = SR_3D_NODE_LIGHT_DIRECTIONAL },
    };
    const sr_3d_mesh_t* const meshes[2] = { &tree_mesh, &cube_mesh };
    countdown = INT32_MAX;
    sr_3d_world_t* worlds[2];
    sr_backbuffer_t* pixmaps[2];
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(WIDTH, HEIGHT, scene_allocator);
    for (uint32_t i = 0; i < 2; ++i)
    {
        const sr_3d_prefab_t prefab = { .nodes = nodes[i], .meshes = meshes, .cameras = &lenses[i], .lights = &lights[i],
            .nodes_count = NODES, .meshes_count = 2, .cameras_count = 1, .lights_count = 1 };
        const sr_3d_scene_t scene = { .environment = &prefab, .camera = CAMERA, .clear = SR_3D_SCENE_CLEAR_COLOR };
        worlds[i] = sr_3d_world_create(&scene, scene_allocator);
        pixmaps[i] = sr_pixmap_create(WIDTH, HEIGHT, NULL, scene_allocator, scene_allocator);
        sr_3d_world_draw(worlds[i], pixmaps[i], z_buffer);
    }
    for (uint32_t n = MESH; n < NODES; ++n)
    {
        const sr_3d_world_node_t* a = sr_3d_world_node(worlds[0], sr_3d_world_instance_node(worlds[0], worlds[0]->root, n));
        const sr_3d_world_node_t* b = sr_3d_world_node(worlds[1], sr_3d_world_instance_node(worlds[1], worlds[1]->root, n));
        expect(memcmp(&a->placement, &b->placement, sizeof(a->placement)) == 0 && a->scope == b->scope && a->parent == b->parent && a->bone == b->bone
            && a->fade == b->fade && a->visible == b->visible && a->pickable == b->pickable, "a node left to its defaults other than one given them");
    }
    const sr_pixel_t* pixels = (const sr_pixel_t*)pixmaps[0]->buffer;
    expect(pixels[HEIGHT / 2 * WIDTH + WIDTH / 2] != pixels[0], "a node left to its defaults isn't drawn");
    expect(memcmp(pixels, pixmaps[1]->buffer, WIDTH * HEIGHT * sizeof(sr_pixel_t)) == 0, "a node left to its defaults drawn other than one given them");
    expect(sr_3d_world_pick(worlds[0], SR_3D_NODE_SCOPE_ALL, SR_INT32_TO_FIXED(WIDTH / 2), SR_INT32_TO_FIXED(HEIGHT / 2), NULL)
        == sr_3d_world_instance_node(worlds[0], worlds[0]->root, MESH), "a node left to its defaults isn't picked");

    // A live node's scope of 0 is none.
    sr_3d_world_node(worlds[0], sr_3d_world_instance_node(worlds[0], worlds[0]->root, MESH))->scope = 0;
    sr_3d_world_draw(worlds[0], pixmaps[0], z_buffer);
    expect(pixels[HEIGHT / 2 * WIDTH + WIDTH / 2] == pixels[0], "a live node of no scope is drawn");

    // A prefab of nothing is a group alone.
    static const sr_3d_prefab_t empty = { .nodes = NULL };
    const sr_3d_world_node_handle_t instance = sr_3d_world_instantiate(worlds[0], &empty, worlds[0]->root);
    expect(sr_3d_world_node(worlds[0], instance) != NULL && sr_3d_world_node(worlds[0], instance)->first_child == SR_3D_WORLD_NODE_NONE, "an instance of an empty prefab");
    for (uint32_t i = 0; i < 2; ++i)
    {
        sr_backbuffer_destroy(pixmaps[i]);
        sr_3d_world_destroy(worlds[i]);
    }
    sr_3d_z_buffer_destroy(z_buffer);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

// The tree as the list of its walk, each node with its depth: a subtree is a run of it.
typedef struct { sr_3d_world_node_handle_t handle; uint32_t depth; } walked_t;
static walked_t tree[512];
static uint32_t tree_count;

static uint32_t subtree_end(uint32_t i)
{
    uint32_t end = i + 1;
    while (end < tree_count && tree[end].depth > tree[i].depth) { ++end; }
    return end;
}

static void tree_insert(uint32_t at, const walked_t* nodes, uint32_t count)
{
    memmove(&tree[at + count], &tree[at], (tree_count - at) * sizeof(tree[0]));
    memcpy(&tree[at], nodes, count * sizeof(tree[0]));
    tree_count += count;
}

static void tree_take(uint32_t at, uint32_t count)
{
    memmove(&tree[at], &tree[at + count], (tree_count - at - count) * sizeof(tree[0]));
    tree_count -= count;
}

// Places a node at random, some without turning them, scaling them or either. No scale is over 1, so that a deep tree's transforms stay in range.
static void place_at_random(const sr_3d_world_t* world, sr_3d_world_node_handle_t handle)
{
    sr_3d_world_node_t* node = sr_3d_world_node(world, handle);
    sr_fixed_t axis[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        node->placement.position[i] = (sr_fixed_t)random_below(8 * SR_FIXED_1) - 4 * SR_FIXED_1;
        // A statement each: compilers differ in which half of an expression they call first.
        node->placement.scale[i] = (sr_fixed_t)(SR_FIXED_1 / 2 + random_below(SR_FIXED_1 / 2));
        if (random_below(8) == 0) { node->placement.scale[i] = -node->placement.scale[i]; }
        axis[i] = (sr_fixed_t)random_below(2 * SR_FIXED_1) - SR_FIXED_1;
    }
    axis[0] += axis[0] == 0;
    sr_3d_quaternion_rotation(&node->placement.rotation, (sr_fixed_t)random_below(360 * SR_FIXED_1), axis[0], axis[1], axis[2]);
    const uint32_t simple = random_below(8);
    if (simple < 3) { node->placement.rotation = (sr_3d_quaternion_t) { 0, 0, 0, SR_3D_QUATERNION_ONE }; }
    if (simple > 0 && simple < 5) { for (uint32_t i = 0; i < 3; ++i) { node->placement.scale[i] = SR_FIXED_1; } }
    node->pose.frame = (uint16_t)random_below(2);
    node->pose.next_frame = (uint16_t)random_below(2);
    node->pose.blend = (sr_fixed_t)random_below(SR_FIXED_1 + 1);
}

// Every node's transform, by the pass, which keeps those that haven't changed, and by
// sr_3d_world_node_transform(), against its line of transforms multiplied along the list. The pass
// leaves out subtrees that are neither visible nor pickable.
static void compare_transforms(sr_3d_world_t* world)
{
    static sr_3d_transform_t line[512];     // The transform at each depth above where the list is.
    sr_3d_world_place_nodes(world);
    uint32_t skipped_depth = UINT32_MAX;    // Of the subtree left out that the list is in.
    for (uint32_t i = 0; i < tree_count && !failed; ++i)
    {
        const sr_3d_world_node_t* node = sr_3d_world_node(world, tree[i].handle);
        const uint32_t depth = tree[i].depth;
        if (depth <= skipped_depth) { skipped_depth = node->visible || node->pickable ? UINT32_MAX : depth; }
        sr_3d_transform_t local;
        sr_3d_transform_from_placement(&local, &node->placement);
        if (depth == 0)
        {
            line[0] = local;
        }
        else
        {
            line[depth] = line[depth - 1];
            if (node->bone != SR_3D_WORLD_NODE_NO_BONE)
            {
                sr_3d_transform_t bone;
                sr_3d_skin_bone_transform(&tree_mesh, &sr_3d_world_node(world, node->parent)->pose, node->bone, &bone);
                sr_3d_transform_multiply(&line[depth], &line[depth], &bone);
            }
            sr_3d_transform_multiply(&line[depth], &line[depth], &local);
        }
        sr_3d_transform_t transform;
        sr_3d_world_node_transform(world, tree[i].handle, &transform);
        expect(skipped_depth != UINT32_MAX || memcmp(&node->world, &line[depth], sizeof(transform)) == 0, "the pass's transform other than its line's multiplied");
        expect(memcmp(&transform, &line[depth], sizeof(transform)) == 0, "a node's transform other than its line's multiplied");
    }
}

// The first light that shines, of those placed, against the one of the lowest index in the list that
// nothing above it hides.
static void compare_light(sr_3d_world_t* world)
{
    const sr_3d_world_node_t* lowest = NULL;
    uint32_t lowest_index = UINT32_MAX;
    for (uint32_t i = 0; i < tree_count; ++i)
    {
        const sr_3d_world_node_t* node = sr_3d_world_node(world, tree[i].handle);
        bool visible = true;
        for (const sr_3d_world_node_t* at = node; at != NULL; at = sr_3d_world_node(world, at->parent)) { visible = visible && at->visible; }
        if (node->kind != SR_3D_NODE_KIND_LIGHT || !visible || !node->placed || (tree[i].handle & 0xffff) >= lowest_index) { continue; }
        lowest = node;
        lowest_index = tree[i].handle & 0xffff;
    }
    world->drawn_scope = 1;
    uint32_t first = world->first_light;
    while (first != SR_3D_WORLD_NO_RUN && !sr_3d_world_light_shines(world, sr_3d_world_at(world, first), 1)) { first = sr_3d_world_at(world, first)->next_drawn; }
    expect((first != SR_3D_WORLD_NO_RUN ? sr_3d_world_at(world, first) : NULL) == lowest, "a light other than the first that shows");
}

// Instances and nodes made, moved and removed in a random order, every walk and the light against
// the list, and now and then every transform.
static void check_random_tree(uint32_t seed)
{
    static walked_t moved[512];
    static const sr_3d_node_light_t light = { .scope = 1, .type = SR_3D_NODE_LIGHT_DIRECTIONAL };
    random_state = seed;
    countdown = INT32_MAX;
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    tree[0].handle = world->root;
    tree[0].depth = 0;
    tree_count = 1;
    for (uint32_t step = 0; step < 4000 && !failed; ++step)
    {
        const uint32_t i = random_below(tree_count);
        const uint32_t depth = tree[i].depth + 1;
        const uint32_t op = random_below(10);
        if (op < 3 && tree_count + 4 <= 512)
        {
            const sr_3d_world_node_handle_t instance = sr_3d_world_instantiate(world, &goblin_prefab, tree[i].handle);
            const walked_t made[4] = { { instance, depth }, { sr_3d_world_instance_node(world, instance, 1), depth + 1 },
                { sr_3d_world_instance_node(world, instance, 2), depth + 2 }, { sr_3d_world_instance_node(world, instance, 3), depth + 1 } };
            tree_insert(i + 1, made, 4);
            for (uint32_t k = 0; k < 4; ++k) { place_at_random(world, made[k].handle); }
        }
        else if (op < 5 && tree_count < 512)
        {
            const bool lights = random_below(2) == 0;
            const walked_t made = { sr_3d_world_node_add(world, lights ? SR_3D_NODE_KIND_LIGHT : SR_3D_NODE_KIND_GROUP, lights ? &light : NULL, tree[i].handle), depth };
            tree_insert(i + 1, &made, 1);
            place_at_random(world, made.handle);
            sr_3d_world_node(world, made.handle)->visible = random_below(4) != 0;
        }
        else if (op < 8 && i != 0)
        {
            const uint32_t count = subtree_end(i) - i;
            const uint32_t parent = random_below(tree_count);
            if (parent >= i && parent < i + count) { continue; }
            const bool skinned = sr_3d_world_node(world, tree[parent].handle)->kind == SR_3D_NODE_KIND_MESH;
            const bool in_place = random_below(2) == 0;
            sr_3d_transform_t before, after;
            sr_3d_world_node_transform(world, tree[i].handle, &before);
            if (skinned) { sr_3d_world_node_reparent_to_bone(world, tree[i].handle, tree[parent].handle, random_below(2), .in_place = in_place); }
            else { sr_3d_world_node_reparent(world, tree[i].handle, tree[parent].handle, .in_place = in_place); }
            // Deep trees of small scales leave an inverse too few bits to compare.
            if (in_place && tree[parent].depth < 4)
            {
                sr_3d_world_node_transform(world, tree[i].handle, &after);
                for (uint32_t k = 0; k < 3; ++k) { expect(abs(after.t[k] - before.t[k]) <= 16, "a node reparented in place moved"); }
            }
            memcpy(moved, &tree[i], count * sizeof(moved[0]));
            for (uint32_t k = 0; k < count; ++k) { moved[k].depth = moved[k].depth - tree[i].depth + tree[parent].depth + 1; }
            tree_take(i, count);
            tree_insert((parent > i ? parent - count : parent) + 1, moved, count);
        }
        else if (i != 0)
        {
            const uint32_t count = subtree_end(i) - i;
            memcpy(moved, &tree[i], count * sizeof(moved[0]));
            sr_3d_world_node_remove(world, tree[i].handle);
            tree_take(i, count);
            for (uint32_t k = 0; k < count; ++k) { expect(sr_3d_world_node(world, moved[k].handle) == NULL, "a removed node's handle gives a node"); }
        }

        uint32_t at = 0;
        for (sr_3d_world_node_handle_t n = world->root; n != SR_3D_WORLD_NODE_NONE && !failed; n = sr_3d_world_node_next(world, world->root, n, false), ++at)
        {
            expect(at < tree_count && tree[at].handle == n, "a walk out of order");
        }
        expect(at == tree_count, "a walk that stops early");
        const uint32_t any = random_below(tree_count);
        const uint32_t end = subtree_end(any);
        expect(failed || sr_3d_world_node_next(world, world->root, tree[any].handle, true) == (end < tree_count ? tree[end].handle : SR_3D_WORLD_NODE_NONE), "a walk that skips children");
        if (!failed) { compare_light(world); }
        // A few nodes change between passes: one placed again, one posed, and one shown or hidden.
        if (step % 4 == 0)
        {
            place_at_random(world, tree[random_below(tree_count)].handle);
            sr_3d_world_node(world, tree[random_below(tree_count)].handle)->pose.blend = (sr_fixed_t)random_below(SR_FIXED_1 + 1);
            sr_3d_world_node_t* shown = sr_3d_world_node(world, tree[random_below(tree_count)].handle);
            shown->visible = random_below(3) != 0;
            shown->pickable = random_below(3) != 0;
        }
        if (step % 8 == 0 && !failed) { compare_transforms(world); }
    }
    while (tree_count > 1 && !failed)
    {
        sr_3d_world_node_remove(world, tree[1].handle);
        tree_take(1, subtree_end(1) - 1);
    }
    expect(failed || (world->free_run == 1 && sr_3d_world_at(world, 1)->run_count == world->nodes.chunks_count * SR_3D_WORLD_CHUNK_NODES - 1), "removed nodes left out of the free runs");
    sr_3d_world_destroy(world);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

// What the order is checked with: cubes whose submeshes, all the same strips, have these
// materials, and sprites.
enum { ORDER_OPAQUE, ORDER_GLASS, ORDER_GLOW, ORDER_DEPTH_ALONE, ORDER_UNDER, ORDER_GLASS_OVER, ORDER_SKY, ORDER_MATERIALS };
#define ORDER_AMBIENT(r_, g_, b_) .emissive = { SR_FLOAT_TO_FIXED(r_), SR_FLOAT_TO_FIXED(g_), SR_FLOAT_TO_FIXED(b_) }, .shading = SR_3D_SHADE_FLAT
static const sr_3d_material_t order_materials[ORDER_MATERIALS] =
{
    [ORDER_OPAQUE] = { ORDER_AMBIENT(0.8f, 0.2f, 0.1f) },
    [ORDER_GLASS] = { ORDER_AMBIENT(0.1f, 0.8f, 0.3f), .transparency = SR_FIXED_1 / 2, .compositing = SR_3D_DEPTH_WRITE_OFF },
    [ORDER_GLOW] = { ORDER_AMBIENT(0.1f, 0.2f, 0.4f), .compositing = SR_3D_DEPTH_WRITE_OFF | SR_3D_BLEND_ADD },
    [ORDER_DEPTH_ALONE] = { ORDER_AMBIENT(0, 0, 0), .transparency = SR_FIXED_1 / 2, .compositing = SR_3D_COLOR_WRITE_OFF },
    [ORDER_UNDER] = { ORDER_AMBIENT(0.9f, 0.9f, 0.2f), .layer = -63 },
    [ORDER_GLASS_OVER] = { ORDER_AMBIENT(0.3f, 0.3f, 0.9f), .transparency = SR_FIXED_1 / 4, .compositing = SR_3D_DEPTH_TEST_OFF, .layer = 63 },
    [ORDER_SKY] = { ORDER_AMBIENT(0.2f, 0.5f, 0.9f), .compositing = SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF },
};
static const bool order_blends[ORDER_MATERIALS] = { [ORDER_GLASS] = true, [ORDER_GLOW] = true, [ORDER_GLASS_OVER] = true };

// Each mesh's materials, by submesh, -1 for a submesh with none and -2 past the last. The others
// change as the worlds do.
#define ORDER_MESHES 7
#define ORDER_SUBMESHES 4
static int8_t order_mesh_materials[ORDER_MESHES][ORDER_SUBMESHES] =
{
    { ORDER_OPAQUE, -2, -2, -2 },
    { ORDER_GLASS, -1, ORDER_GLOW, -2 },
    { ORDER_GLASS, ORDER_OPAQUE, ORDER_GLOW, ORDER_DEPTH_ALONE },
    { ORDER_GLASS_OVER, ORDER_GLASS, ORDER_OPAQUE, ORDER_UNDER },
    { -1, ORDER_UNDER, -2, -2 },
    { -1, -2, -2, -2 },
    { ORDER_SKY, ORDER_OPAQUE, -2, -2 },
};
static sr_3d_submesh_t order_submeshes[ORDER_MESHES][ORDER_SUBMESHES];

// The materials of which nodes have copies of their own, by the nodes' places: -1 for a submesh that
// shares its mesh's. A place's are its node's alone, by its handle.
static struct { sr_3d_world_node_handle_t node; int8_t materials[ORDER_SUBMESHES]; } order_own[MODEL_NODES];

// What a submesh of a node is drawn with, as order_mesh_materials.
static int32_t order_material(sr_3d_world_node_handle_t node, const int8_t* mesh_materials, uint32_t submesh)
{
    const uint32_t place = node & 0xffff;
    const bool own = mesh_materials[submesh] >= 0 && order_own[place].node == node && order_own[place].materials[submesh] >= 0;
    return own ? order_own[place].materials[submesh] : mesh_materials[submesh];
}
static sr_3d_mesh_t order_meshes[ORDER_MESHES];

static uint8_t order_bits[8] = { 0x3c, 0x7e, 0xff, 0xff, 0xff, 0xff, 0x7e, 0x3c };
static sr_alpha_texel_t order_texels[4] = { sr_alpha_texel(200, 40, 200, 255), sr_alpha_texel(200, 40, 200, 90), sr_alpha_texel(40, 200, 200, 90), sr_alpha_texel(40, 200, 200, 200) };
static const sr_backbuffer_t order_alpha_image = { .buffer = (uint8_t*)order_texels, .width = 2, .height = 2, .pitch = 2 * sizeof(sr_alpha_texel_t), .scissor_x1 = 1, .scissor_y1 = 1,
    .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external) };
static sr_sprite_sheet_t order_bitmap_sheet;
static const sr_sprite_sheet_t order_alpha_sheet = { .image = &order_alpha_image };
#define ORDER_SPRITES 4
#define ORDER_SPRITE(sheet_, compositing_, layer_) { .sheet = (sheet_), .size = { 2 * SR_FIXED_1, 2 * SR_FIXED_1 }, .compositing = (compositing_), .color = SR_PIXEL_YELLOW, .layer = (layer_) }
static const sr_3d_sprite_t order_sprites[ORDER_SPRITES] =
{
    ORDER_SPRITE(&order_bitmap_sheet, 0, 0),
    ORDER_SPRITE(&order_bitmap_sheet, SR_3D_BLEND_ADD | SR_3D_DEPTH_WRITE_OFF, 0),
    ORDER_SPRITE(&order_alpha_sheet, SR_3D_DEPTH_WRITE_OFF, 0),
    ORDER_SPRITE(&order_alpha_sheet, 0, 63),
};

// A part as it should be drawn.
typedef struct { uint32_t node, submeshes; int32_t layer; bool blends, unsorted; sr_fixed_t depth; uint32_t index; } ordered_t;
static ordered_t ordered[1024];

static int compare_ordered(const void* left, const void* right)
{
    const ordered_t* a = (const ordered_t*)left;
    const ordered_t* b = (const ordered_t*)right;
    if (a->layer != b->layer) { return a->layer < b->layer ? -1 : 1; }
    if (a->blends != b->blends) { return b->blends ? -1 : 1; }
    if (!a->blends && a->unsorted != b->unsorted) { return a->unsorted ? -1 : 1; }
    if (a->blends && a->depth != b->depth) { return a->depth < b->depth ? -1 : 1; }
    if (!a->blends && !a->unsorted && a->depth != b->depth) { return a->depth > b->depth ? -1 : 1; }
    if (a->node != b->node) { return (a->node & 0xffff) < (b->node & 0xffff) ? -1 : 1; }
    return a->index < b->index ? -1 : a->index > b->index;
}

// Whether a node is drawn as the world's last draw left it, and with what alpha.
static uint32_t shown_alpha(const sr_3d_world_t* world, const sr_3d_world_node_t* node, uint32_t scope)
{
    if ((node->scope & scope) == 0) { return 0; }
    uint32_t alphas[64];
    uint32_t count = 0;
    for (const sr_3d_world_node_t* at = node; at != NULL; at = sr_3d_world_node(world, at->parent))
    {
        if (!at->visible) { return 0; }
        alphas[count++] = 255u - at->fade;
    }
    uint32_t alpha = alphas[--count];
    while (count > 0) { alpha = (alpha * alphas[--count] + 127) / 255; }
    return alpha;
}

// The parts of a draw, in order, against those the world's nodes should have, sorted. Shuffled, the
// nodes are in a random order before the library sorts them.
static void compare_order(sr_3d_world_t* world, uint32_t scope, bool has_z_buffer, bool shuffled)
{
    uint32_t count = 0;
    for (sr_3d_world_node_handle_t n = world->root; n != SR_3D_WORLD_NODE_NONE; n = sr_3d_world_node_next(world, world->root, n, false))
    {
        const sr_3d_world_node_t* node = sr_3d_world_node(world, n);
        if (node->kind != SR_3D_NODE_KIND_MESH && node->kind != SR_3D_NODE_KIND_SPRITE) { continue; }
        const uint32_t alpha = shown_alpha(world, node, scope);
        const sr_3d_transform_t* camera = &world->drawn_camera.transform;
        int64_t depth = 0;
        for (uint32_t k = 0; k < 3; ++k) { depth += (int64_t)(node->world.t[k] - camera->t[k]) * camera->m[k][2]; }
        uint32_t index = 0;
        static const int32_t layers[] = { -63, 0, 63 };
        for (uint32_t kind = 0; kind < 6; ++kind)
        {
            const int32_t layer = layers[kind / 2];
            const bool blends = kind % 2 != 0;
            ordered_t part = { n, 0, layer, blends || alpha != 255, !has_z_buffer, (sr_fixed_t)(depth >> SR_FIXED_SHIFT), index };
            bool there = false;
            if (node->kind == SR_3D_NODE_KIND_SPRITE)
            {
                const sr_3d_sprite_t* sprite = (const sr_3d_sprite_t*)node->object;
                there = sprite->layer == layer && (sprite != &order_sprites[0]) == blends;
            }
            else
            {
                const int8_t* materials = order_mesh_materials[(const sr_3d_mesh_t*)node->object - order_meshes];
                bool whole = true;
                for (uint32_t i = 0; i < ORDER_SUBMESHES; ++i)
                {
                    const int32_t material = order_material(n, materials, i);
                    if (material < 0) { continue; }
                    const bool in = order_materials[material].layer == layer && order_blends[material] == blends;
                    part.submeshes |= in ? 1u << i : 0;
                    part.unsorted = part.unsorted || (in && (material == ORDER_SKY || material == ORDER_DEPTH_ALONE));
                    whole = whole && in;
                }
                there = part.submeshes != 0;
                if (whole) { part.submeshes = 0; }
            }
            if (!there) { continue; }
            expect(node->drawn_alpha == 0, "an alpha kept between draws");
            ++index;
            if (alpha != 0) { ordered[count++] = part; }
        }
    }
    qsort(ordered, count, sizeof(ordered[0]), &compare_ordered);

    sr_3d_world_place_nodes(world);
    sr_3d_world_order_t order = { sr_3d_world_list_drawn(world, scope, has_z_buffer), SR_3D_WORLD_NO_RUN, SR_3D_WORLD_NO_RUN, 0, 0, has_z_buffer };
    if (shuffled && order.first != SR_3D_WORLD_NO_RUN)
    {
        static uint32_t listed[1024];
        uint32_t listed_count = 0;
        for (uint32_t i = order.first; i != SR_3D_WORLD_NO_RUN; i = sr_3d_world_at(world, i)->next_drawn) { listed[listed_count++] = i; }
        for (uint32_t i = listed_count; i > 1; --i)
        {
            const uint32_t k = random_below(i);
            const uint32_t swapped = listed[i - 1];
            listed[i - 1] = listed[k];
            listed[k] = swapped;
        }
        for (uint32_t i = 0; i < listed_count; ++i)
        {
            sr_3d_world_at(world, listed[i])->next_drawn = (uint16_t)(i + 1 < listed_count ? listed[i + 1] : SR_3D_WORLD_NO_RUN);
        }
        order.first = listed[0];
    }
    order.first = sr_3d_world_sort_drawn(world, order.first);
    uint32_t at = 0;
    while (sr_3d_world_order_next(world, &order) != SR_3D_WORLD_NO_RUN)
    {
        expect(at < count && order.node == (ordered[at].node & 0xffff) && order.submeshes == ordered[at].submeshes, "parts drawn out of order");
        ++at;
    }
    expect(at == count, "parts left out of a draw");
}

// Worlds that change at random, their materials and nodes' own too: what each draws, in what order, and that the
// order is the same whatever order the nodes are sorted from.
static void check_order(uint32_t seed)
{
    enum { WIDTH = 48, HEIGHT = 32, NODES = 160 };
    static sr_3d_world_node_handle_t nodes[NODES];
    static const sr_3d_node_camera_t lens = { .fovy = 70 * SR_FIXED_1, .near = SR_FIXED_1 / 2, .far = 100 * SR_FIXED_1, .scope = 1 };
    const sr_3d_submesh_t* strips = &cube_mesh.submeshes[0];
    for (uint32_t m = 0; m < ORDER_MESHES; ++m)
    {
        order_meshes[m] = cube_mesh;
        order_meshes[m].submeshes = order_submeshes[m];
        order_meshes[m].submeshes_count = 0;
        for (uint32_t i = 0; i < ORDER_SUBMESHES && order_mesh_materials[m][i] != -2; ++i)
        {
            order_submeshes[m][i] = *strips;
            order_submeshes[m][i].material = order_mesh_materials[m][i] < 0 ? NULL : &order_materials[order_mesh_materials[m][i]];
            ++order_meshes[m].submeshes_count;
        }
    }
    // A mesh and a sprite under it, then another mesh.
    sr_3d_node_t pair_nodes[4] =
    {
        [1] = CHECK_NODE(1, 0, 0, SR_3D_NODE_KIND_MESH, 0, 0),
        CHECK_NODE(1, 1, 0, SR_3D_NODE_KIND_SPRITE, 0, 0),
        CHECK_NODE(1, 0, 0, SR_3D_NODE_KIND_MESH, 1, 0),
    };
    for (uint32_t i = 1; i < 4; ++i) { pair_nodes[i].scope = 1; pair_nodes[i].frame = 0; }
    const sr_3d_mesh_t* const pair_meshes[2] = { &order_meshes[3], &order_meshes[2] };
    const sr_3d_sprite_t* const pair_sprites[1] = { &order_sprites[2] };
    const sr_3d_prefab_t pair = { .nodes = pair_nodes, .meshes = pair_meshes, .sprites = pair_sprites, .nodes_count = 4, .meshes_count = 2, .sprites_count = 1 };

    random_state = seed;
    countdown = INT32_MAX;
    memset(order_own, 0, sizeof(order_own));
    sr_backbuffer_t* pixmap = sr_pixmap_create(WIDTH, HEIGHT, NULL, scene_allocator, scene_allocator);
    sr_backbuffer_t* bitmap = sr_bitmap_create(8, 8, order_bits, scene_allocator, scene_allocator);
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(WIDTH, HEIGHT, scene_allocator);
    order_bitmap_sheet.image = bitmap;
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    world->clear = SR_3D_SCENE_CLEAR_COLOR;
    world->camera = sr_3d_world_node_add(world, SR_3D_NODE_KIND_CAMERA, &lens, world->root);
    uint32_t count = 0;
    for (uint32_t step = 0; step < 600 && !failed; ++step)
    {
        for (uint32_t changes = 1 + random_below(6); changes > 0; --changes)
        {
            const uint32_t i = count != 0 ? random_below(count) : 0;
            const uint32_t op = random_below(14);
            if ((op < 5 && count < NODES) || count == 0)
            {
                const sr_3d_world_node_handle_t parent = count != 0 && random_below(3) == 0 ? nodes[i] : world->root;
                const sr_3d_world_node_handle_t made = op == 0 ? sr_3d_world_instantiate(world, &pair, parent)
                    : op < 3 ? sr_3d_world_node_add(world, SR_3D_NODE_KIND_SPRITE, &order_sprites[random_below(ORDER_SPRITES)], parent)
                    : sr_3d_world_node_add(world, SR_3D_NODE_KIND_MESH, &order_meshes[random_below(ORDER_MESHES)], parent);
                nodes[count++] = made;
                place_at_random(world, made);
            }
            else if (op < 7)
            {
                sr_3d_world_node_remove(world, nodes[i]);
                uint32_t kept = 0;
                for (uint32_t k = 0; k < count; ++k)
                {
                    if (sr_3d_world_node(world, nodes[k]) != NULL) { nodes[kept++] = nodes[k]; }
                }
                count = kept;
            }
            else if (op < 9) { place_at_random(world, nodes[i]); }
            else if (op == 9) { sr_3d_world_node(world, nodes[i])->visible = random_below(3) != 0; }
            else if (op == 10) { sr_3d_world_node(world, nodes[i])->fade = (uint8_t)(random_below(2) == 0 ? 0 : random_below(256)); }
            else if (op == 11) { sr_3d_world_node(world, nodes[i])->scope = 1 + random_below(2); }
            else if (op == 12)
            {
                // One of a node's submeshes gets a material of its own.
                const sr_3d_world_node_t* node = sr_3d_world_node(world, nodes[i]);
                if (node->kind != SR_3D_NODE_KIND_MESH) { continue; }
                const uint32_t submesh = random_below(ORDER_SUBMESHES);
                if (order_mesh_materials[(const sr_3d_mesh_t*)node->object - order_meshes][submesh] < 0) { continue; }
                const uint32_t place = nodes[i] & 0xffff;
                if (order_own[place].node != nodes[i])
                {
                    order_own[place].node = nodes[i];
                    memset(order_own[place].materials, -1, sizeof(order_own[place].materials));
                }
                order_own[place].materials[submesh] = (int8_t)random_below(ORDER_MATERIALS);
                *sr_3d_world_node_unshare_material(world, nodes[i], submesh) = order_materials[order_own[place].materials[submesh]];
            }
            else
            {
                const uint32_t m = random_below(ORDER_MESHES);
                const uint32_t submesh = random_below(ORDER_SUBMESHES);
                if (order_mesh_materials[m][submesh] < 0) { continue; }
                order_mesh_materials[m][submesh] = (int8_t)random_below(ORDER_MATERIALS);
                order_submeshes[m][submesh].material = &order_materials[order_mesh_materials[m][submesh]];
            }
        }
        // Around the nodes, now and then from the other side.
        sr_3d_placement_t* camera = &sr_3d_world_node(world, world->camera)->placement;
        const sr_fixed_t degrees = (sr_fixed_t)random_below(20) * SR_FIXED_1 + (random_below(8) == 0 ? 180 * SR_FIXED_1 : 0);
        sr_fixed_t sina, cosa;
        sr_maths_trig(degrees, &sina, &cosa);
        sr_3d_quaternion_rotation(&camera->rotation, degrees, 0, SR_FIXED_1, 0);
        camera->position[0] = 9 * sina;
        camera->position[2] = 9 * cosa;

        sr_3d_world_draw(world, pixmap, z_buffer);
        for (uint32_t i = 0; i < 4; ++i) { compare_order(world, lens.scope, i < 2, i % 2 != 0); }
    }
    sr_3d_world_destroy(world);
    sr_3d_z_buffer_destroy(z_buffer);
    sr_backbuffer_destroy(bitmap);
    sr_backbuffer_destroy(pixmap);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

// What shows where the z-buffer doesn't settle it, of two cubes in the middle of the view: the first
// node's and the second's materials, and how far away they are.
static void check_order_shown(void)
{
    enum { WIDTH = 48, HEIGHT = 32, FIRST = 0, SECOND, NEITHER };
    static const sr_3d_material_t red = { ORDER_AMBIENT(1.0f, 0, 0) };
    static const sr_3d_material_t blue = { ORDER_AMBIENT(0, 0, 1.0f) };
    static const sr_3d_material_t sky = { ORDER_AMBIENT(0, 0, 1.0f), .compositing = SR_3D_DEPTH_TEST_OFF | SR_3D_DEPTH_WRITE_OFF };
    static const sr_3d_material_t mask = { ORDER_AMBIENT(0, 0, 0), .compositing = SR_3D_COLOR_WRITE_OFF };
    static const struct { const sr_3d_material_t* materials[2]; int32_t away[2]; sr_fixed_t scale; bool has_z_buffer; uint32_t shows; const char* what; } cases[] =
    {
        { { &red, &blue }, { 5, 10 }, SR_FIXED_1, true, FIRST, "the nearer of two cubes doesn't show" },
        { { &red, &blue }, { 5, 10 }, SR_FIXED_1, false, SECOND, "two cubes without a z-buffer aren't in the order of their nodes" },
        { { &red, &sky }, { 5, 10 }, SR_FIXED_1, true, FIRST, "a sky covers what is nearer" },
        { { &red, &sky }, { 10, 5 }, SR_FIXED_1, true, FIRST, "a sky whose origin is nearer covers the rest" },
        // Its front is 6 away though its middle is further than the other cube's.
        { { &mask, &blue }, { 11, 9 }, 5 * SR_FIXED_1, true, NEITHER, "what writes depth alone doesn't hide what its front is before" },
    };
    static const sr_3d_node_camera_t lens = { .fovy = 60 * SR_FIXED_1, .near = SR_FIXED_1, .far = 100 * SR_FIXED_1, .scope = 1 };
    countdown = INT32_MAX;
    sr_backbuffer_t* pixmap = sr_pixmap_create(WIDTH, HEIGHT, NULL, scene_allocator, scene_allocator);
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(WIDTH, HEIGHT, scene_allocator);
    for (uint32_t c = 0; c < sizeof(cases) / sizeof(cases[0]); ++c)
    {
        sr_3d_submesh_t submeshes[2];
        sr_3d_mesh_t meshes[2];
        sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
        world->clear = SR_3D_SCENE_CLEAR_COLOR;
        world->camera = sr_3d_world_node_add(world, SR_3D_NODE_KIND_CAMERA, &lens, world->root);
        for (uint32_t i = 0; i < 2; ++i)
        {
            submeshes[i] = cube_mesh.submeshes[0];
            submeshes[i].material = cases[c].materials[i];
            meshes[i] = cube_mesh;
            meshes[i].submeshes = &submeshes[i];
            meshes[i].submeshes_count = 1;
            meshes[i].vertex_colors = NULL;
            meshes[i].color[0] = meshes[i].color[1] = meshes[i].color[2] = 255;
            sr_3d_placement_t* placement = &sr_3d_world_node(world, sr_3d_world_node_add(world, SR_3D_NODE_KIND_MESH, &meshes[i], world->root))->placement;
            placement->position[2] = -cases[c].away[i] * SR_FIXED_1;
            if (i == 0) { for (uint32_t k = 0; k < 3; ++k) { placement->scale[k] = cases[c].scale; } }
        }
        sr_3d_world_draw(world, pixmap, cases[c].has_z_buffer ? z_buffer : NULL);
        uint8_t r, g, b;
        sr_unpack_pixel(((const sr_pixel_t*)sr_backbuffer_row(pixmap, HEIGHT / 2))[WIDTH / 2], &r, &g, &b);
        const uint32_t shows = r > 128 ? FIRST : b > 128 ? SECOND : NEITHER;
        expect(shows == cases[c].shows, cases[c].what);
        sr_3d_world_destroy(world);
    }
    sr_3d_z_buffer_destroy(z_buffer);
    sr_backbuffer_destroy(pixmap);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

// Picks, at every pixel, against what is drawn there. Each mesh and sprite has a colour of its own,
// unlit, so that a pixel says which is there. What a scope's picks should hit is what is drawn once
// everything is visible and opaque and the scopes of all that it shouldn't reach are 0.
#define PICK_OBJECTS 40
static sr_pixel_t pick_color(uint32_t object)
{
    static const uint8_t levels[4] = { 0, 85, 170, 255 };
    const uint32_t i = object + 1;  // 0 is the background's, black.
    return sr_pack_pixel(levels[i & 3], levels[(i >> 2) & 3], levels[(i >> 4) & 3]);
}

// The object whose colour is nearest a pixel's, as lighting can round one, or -1 for the background.
static int32_t pick_object(sr_pixel_t pixel)
{
    int32_t nearest = -1;
    int32_t least = INT32_MAX;
    uint8_t r, g, b;
    sr_unpack_pixel(pixel, &r, &g, &b);
    for (int32_t i = -1; i < PICK_OBJECTS; ++i)
    {
        uint8_t of_r, of_g, of_b;
        sr_unpack_pixel(i < 0 ? SR_PIXEL_BLACK : pick_color((uint32_t)i), &of_r, &of_g, &of_b);
        const int32_t off = (r - of_r) * (r - of_r) + (g - of_g) * (g - of_g) + (b - of_b) * (b - of_b);
        if (off < least)
        {
            least = off;
            nearest = i;
        }
    }
    return nearest;
}

// Which of the objects' nodes a pick gives, or -1.
static int32_t pick_at(const sr_3d_world_t* world, const sr_3d_world_node_handle_t* nodes, uint32_t scope, sr_fixed_t x, sr_fixed_t y, sr_3d_hit_t* hit)
{
    hit->t = SR_FIXED_MAX;
    const sr_3d_world_node_handle_t node = sr_3d_world_pick(world, scope, x, y, hit);
    int32_t picked = -1;
    for (int32_t i = 0; i < PICK_OBJECTS; ++i)
    {
        if (nodes[i] == node) { picked = i; }
    }
    expect((node == SR_3D_WORLD_NODE_NONE) == (picked < 0) && (picked < 0) == (hit->t == SR_FIXED_MAX), "a pick's node and hit that differ");
    return picked;
}

// Whether an object, or -1 for none, is what a pick gives within a pixel of a point, as an edge can
// be out by under one (sr_3d_pick_mesh()). Or whether it is so little behind what is picked that the
// z-buffer can't tell them apart, 1/64 here, where the first drawn shows.
static bool pick_near(const sr_3d_world_t* world, const sr_3d_world_node_handle_t* nodes, uint32_t scope, int32_t x, int32_t y, int32_t object)
{
    for (int32_t i = 0; i < 33 * 33; ++i)
    {
        const sr_fixed_t at_x = SR_INT32_TO_FIXED(x) + (i % 33 - 16) * (SR_FIXED_1 / 16);
        const sr_fixed_t at_y = SR_INT32_TO_FIXED(y) + (i / 33 - 16) * (SR_FIXED_1 / 16);
        sr_3d_hit_t hit, behind;
        const int32_t picked = pick_at(world, nodes, scope, at_x, at_y, &hit);
        if (picked == object) { return true; }
        if (picked < 0 || object < 0) { continue; }
        sr_3d_world_node_t* node = sr_3d_world_node(world, nodes[picked]);
        const uint32_t kept = node->scope;
        node->scope = 0;
        const int32_t next = pick_at(world, nodes, scope, at_x, at_y, &behind);
        node->scope = kept;
        if (next == object && behind.t - hit.t < SR_FIXED_1 / 64) { return true; }
    }
    return false;
}

static void check_picking(uint32_t seed)
{
    enum { WIDTH = 64, HEIGHT = 48, STEPS = 40 };
    static const sr_3d_node_camera_t lens = { .fovy = 60 * SR_FIXED_1, .near = SR_FIXED_1 / 2, .far = 100 * SR_FIXED_1, .scope = 1 };
    static const sr_3d_material_t unlit = { .emissive = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 }, .shading = SR_3D_SHADE_FLAT };
    static sr_3d_mesh_t meshes[PICK_OBJECTS];
    static sr_3d_sprite_t sprites[PICK_OBJECTS];
    static int32_t picked[HEIGHT][WIDTH];
    static int32_t drawn[HEIGHT][WIDTH];
    sr_3d_submesh_t strips = cube_mesh.submeshes[0];
    strips.material = &unlit;

    random_state = seed;
    countdown = INT32_MAX;
    sr_backbuffer_t* pixmap = sr_pixmap_create(WIDTH, HEIGHT, NULL, scene_allocator, scene_allocator);
    sr_backbuffer_t* bitmap = sr_bitmap_create(8, 8, order_bits, scene_allocator, scene_allocator);
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(WIDTH, HEIGHT, scene_allocator);
    const sr_sprite_sheet_t sheet = { .image = bitmap };
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    world->clear = SR_3D_SCENE_CLEAR_COLOR;
    world->camera = sr_3d_world_node_add(world, SR_3D_NODE_KIND_CAMERA, &lens, world->root);
    sr_3d_world_node(world, world->camera)->placement.position[2] = 9 * SR_FIXED_1;
    expect(sr_3d_world_pick(world, SR_3D_NODE_SCOPE_ALL, 0, 0, NULL) == SR_3D_WORLD_NODE_NONE, "a pick in a world never drawn");

    // Every fifth holds nothing, and a third of them all are under another.
    sr_3d_world_node_handle_t nodes[PICK_OBJECTS];
    for (uint32_t i = 0; i < PICK_OBJECTS; ++i)
    {
        meshes[i] = cube_mesh;
        meshes[i].submeshes = &strips;
        meshes[i].submeshes_count = 1;
        meshes[i].vertex_colors = NULL;
        sr_unpack_pixel(pick_color(i), &meshes[i].color[0], &meshes[i].color[1], &meshes[i].color[2]);
        sprites[i] = (sr_3d_sprite_t) { .sheet = &sheet, .size = { 2 * SR_FIXED_1, 2 * SR_FIXED_1 }, .color = pick_color(i) };
        const sr_3d_world_node_handle_t parent = i != 0 && random_below(3) == 0 ? nodes[random_below(i)] : world->root;
        nodes[i] = i % 5 == 4 ? sr_3d_world_node_add(world, SR_3D_NODE_KIND_GROUP, NULL, parent)
            : i % 2 == 0 ? sr_3d_world_node_add(world, SR_3D_NODE_KIND_SPRITE, &sprites[i], parent)
            : sr_3d_world_node_add(world, SR_3D_NODE_KIND_MESH, &meshes[i], parent);
    }

    uint32_t hits = 0;
    uint32_t inexact = 0;
    uint32_t wrong = 0;
    for (uint32_t step = 0; step < STEPS && !failed; ++step)
    {
        uint32_t scopes[PICK_OBJECTS];
        for (uint32_t i = 0; i < PICK_OBJECTS; ++i)
        {
            place_at_random(world, nodes[i]);
            sr_3d_world_node_t* node = sr_3d_world_node(world, nodes[i]);
            node->visible = random_below(8) != 0;
            node->pickable = random_below(8) != 0;
            node->fade = random_below(8) != 0 ? 0 : 255;
            node->scope = random_below(4);
            scopes[i] = node->scope;
        }
        sr_3d_world_draw(world, pixmap, z_buffer);
        const uint32_t scope = 1 + random_below(3);
        for (int32_t y = 0; y < HEIGHT; ++y)
        {
            for (int32_t x = 0; x < WIDTH; ++x)
            {
                sr_3d_hit_t hit;
                picked[y][x] = pick_at(world, nodes, scope, SR_INT32_TO_FIXED(x), SR_INT32_TO_FIXED(y), &hit);
                const sr_3d_world_node_handle_t node = picked[y][x] >= 0 ? nodes[picked[y][x]] : SR_3D_WORLD_NODE_NONE;
                // Nothing is nearer than the hit, and no hit is needed.
                if ((x + y) % 16 == 0)
                {
                    expect(sr_3d_world_pick(world, scope, SR_INT32_TO_FIXED(x), SR_INT32_TO_FIXED(y), NULL) == node, "a pick with no hit that differs");
                    expect(node == SR_3D_WORLD_NODE_NONE || sr_3d_world_pick(world, scope, SR_INT32_TO_FIXED(x), SR_INT32_TO_FIXED(y), &hit) == SR_3D_WORLD_NODE_NONE, "a pick past the farthest wanted");
                }
            }
        }

        for (uint32_t i = 0; i < PICK_OBJECTS; ++i)
        {
            bool reached = (scopes[i] & scope) != 0;
            for (sr_3d_world_node_handle_t n = nodes[i]; n != SR_3D_WORLD_NODE_NONE; n = sr_3d_world_node(world, n)->parent) { reached = reached && sr_3d_world_node(world, n)->pickable; }
            sr_3d_world_node(world, nodes[i])->scope = reached ? lens.scope : 0;
        }
        for (uint32_t i = 0; i < PICK_OBJECTS; ++i)
        {
            sr_3d_world_node(world, nodes[i])->visible = true;
            sr_3d_world_node(world, nodes[i])->fade = 0;
        }
        sr_3d_world_draw(world, pixmap, z_buffer);
        for (int32_t y = 0; y < HEIGHT; ++y)
        {
            for (int32_t x = 0; x < WIDTH; ++x) { drawn[y][x] = pick_object(((const sr_pixel_t*)sr_backbuffer_row(pixmap, y))[x]); }
        }
        for (uint32_t i = 0; i < PICK_OBJECTS; ++i) { sr_3d_world_node(world, nodes[i])->scope = scopes[i]; }
        for (int32_t y = 0; y < HEIGHT; ++y)
        {
            for (int32_t x = 0; x < WIDTH; ++x)
            {
                hits += picked[y][x] >= 0;
                if (picked[y][x] == drawn[y][x]) { continue; }
                ++inexact;
                wrong += !pick_near(world, nodes, scope, x, y, drawn[y][x]);
            }
        }
    }
    if (wrong > 0) { fprintf(stderr, "sr_3d_world_pick, seed %u: %u wrong, %u at edges, %u hits\n", (unsigned)seed, (unsigned)wrong, (unsigned)(inexact - wrong), (unsigned)hits); }
    expect(wrong == 0 && inexact < hits / 20 && hits > STEPS * WIDTH * HEIGHT / 10, "picks other than what is drawn");
    sr_3d_world_destroy(world);
    sr_3d_z_buffer_destroy(z_buffer);
    sr_backbuffer_destroy(bitmap);
    sr_backbuffer_destroy(pixmap);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

// What a pick makes of nodes changed since the draw: one box over the middle of the viewport.
static void check_picking_changes(void)
{
    enum { WIDTH = 32, HEIGHT = 32 };
    static const sr_3d_node_camera_t lens = { .fovy = 60 * SR_FIXED_1, .near = SR_FIXED_1 / 2, .far = 100 * SR_FIXED_1, .scope = 1 };
    const sr_fixed_t middle = SR_INT32_TO_FIXED(WIDTH / 2);
    countdown = INT32_MAX;
    sr_backbuffer_t* pixmap = sr_pixmap_create(WIDTH, HEIGHT, NULL, scene_allocator, scene_allocator);
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    world->camera = sr_3d_world_node_add(world, SR_3D_NODE_KIND_CAMERA, &lens, world->root);
    sr_3d_world_node(world, world->camera)->placement.position[2] = 9 * SR_FIXED_1;
    sr_3d_world_draw(world, pixmap, NULL);

    const sr_3d_world_node_handle_t group = sr_3d_world_node_add(world, SR_3D_NODE_KIND_GROUP, NULL, world->root);
    const sr_3d_world_node_handle_t box = sr_3d_world_node_add(world, SR_3D_NODE_KIND_MESH, &cube_mesh, group);
#define PICK_MIDDLE(scope_) sr_3d_world_pick(world, scope_, middle, middle, NULL)
    expect(PICK_MIDDLE(1) == SR_3D_WORLD_NODE_NONE, "a node picked before it was drawn");
    sr_3d_world_draw(world, pixmap, NULL);
    expect(PICK_MIDDLE(1) == box && PICK_MIDDLE(0) == SR_3D_WORLD_NODE_NONE, "a box picked by scope");
    sr_3d_world_node(world, group)->placement.position[0] = 50 * SR_FIXED_1;
    expect(PICK_MIDDLE(1) == box, "a node picked other than where it was drawn");
    sr_3d_world_draw(world, pixmap, NULL);
    expect(PICK_MIDDLE(1) == SR_3D_WORLD_NODE_NONE, "a node picked where it isn't drawn");

    sr_3d_world_node(world, group)->placement.position[0] = 0;
    sr_3d_world_draw(world, pixmap, NULL);
    sr_3d_world_node(world, group)->visible = false;
    expect(PICK_MIDDLE(1) == box, "a node not picked once hidden");
    sr_3d_world_node(world, group)->placement.position[0] = 50 * SR_FIXED_1;
    sr_3d_world_draw(world, pixmap, NULL);
    expect(PICK_MIDDLE(1) == SR_3D_WORLD_NODE_NONE, "a hidden node picked where it was before");
    sr_3d_world_node(world, group)->placement.position[0] = 0;
    sr_3d_world_draw(world, pixmap, NULL);
    expect(PICK_MIDDLE(1) == box, "a hidden node not picked where it is");

    // Neither visible nor pickable, it isn't placed, so it is picked again only once drawn.
    sr_3d_world_node(world, group)->pickable = false;
    expect(PICK_MIDDLE(1) == SR_3D_WORLD_NODE_NONE, "a node picked that isn't pickable");
    sr_3d_world_draw(world, pixmap, NULL);
    sr_3d_world_node(world, group)->pickable = true;
    expect(PICK_MIDDLE(1) == SR_3D_WORLD_NODE_NONE, "a node picked that wasn't placed");
    sr_3d_world_draw(world, pixmap, NULL);
    expect(PICK_MIDDLE(1) == box, "a node not picked once placed again");

    sr_3d_world_node_remove(world, group);
    expect(PICK_MIDDLE(1) == SR_3D_WORLD_NODE_NONE, "a removed node picked");
    sr_3d_world_node_add(world, SR_3D_NODE_KIND_MESH, &cube_mesh, world->root);
    expect(PICK_MIDDLE(1) == SR_3D_WORLD_NODE_NONE, "a node picked for the one drawn in its place");
#undef PICK_MIDDLE
    sr_3d_world_destroy(world);
    sr_backbuffer_destroy(pixmap);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

// Animation. Two animations: a door's, on its hinge, which changes one of each property, and the
// body's, on the instance, which poses two skins. The skins' clips have the same times as the
// body's but key frames elsewhere, in another order, so a skin posed by the wrong ones shows.
enum { ANIMATED_GROUP, ANIMATED_HINGE, ANIMATED_PANEL, ANIMATED_SIGN, ANIMATED_BODY, ANIMATED_TWIN, ANIMATED_NODES };
enum { DOOR_OPEN, DOOR_SHUT, DOOR_CLIPS };
enum { BODY_WALK, BODY_RUN, BODY_JUMP, BODY_CLIPS };
#define DOOR_VALUES 14
#define DOOR_FRAMES 4

static const sr_3d_node_channel_t door_channels[] =
{
    { ANIMATED_SIGN, SR_3D_NODE_CHANNEL_FRAME, 0 },
    { ANIMATED_HINGE, SR_3D_NODE_CHANNEL_ROTATION, 0 },
    { ANIMATED_PANEL, SR_3D_NODE_CHANNEL_TRANSLATION, 0 },
    { ANIMATED_PANEL, SR_3D_NODE_CHANNEL_SCALE, 0 },
    { ANIMATED_PANEL, SR_3D_NODE_CHANNEL_FADE, 0 },
    { ANIMATED_SIGN, SR_3D_NODE_CHANNEL_VISIBLE, 0 },
    { ANIMATED_SIGN, SR_3D_NODE_CHANNEL_PICKABLE, 0 },
};
#define ONE SR_FIXED_1
static const int32_t door_frames[DOOR_FRAMES * DOOR_VALUES] =
{
    5, 0, 0, 0, SR_3D_QUATERNION_ONE, 0, 0, 0, ONE, ONE, -ONE, 255, 1, 0,
    7, 0, SR_3D_QUATERNION_ONE, 0, 0, 4 * ONE, -2 * ONE, ONE, 3 * ONE, ONE, ONE, 55, 0, 1,
    2, 0, 0, SR_3D_QUATERNION_ONE, 0, 9 * ONE, 0, 0, ONE, 2 * ONE, ONE, 10, 1, 1,
    3, SR_3D_QUATERNION_ONE, 0, 0, 0, 0, 0, 5 * ONE, ONE, ONE, ONE, 0, 0, 0,
};
static const sr_fixed_t door_times[2] = { 0, 2 * ONE };
static const sr_3d_animation_clip_t door_clips[DOOR_CLIPS] =
{
    { .frame_times = door_times, .first_frame = 0, .frames_count = 2 },
    { .frames_per_second = ONE, .first_frame = 2, .frames_count = 2 },
};
static const sr_3d_node_channel_t body_channels[1] = { { ANIMATED_BODY, SR_3D_NODE_CHANNEL_TRANSLATION, 0 } };
static const int32_t body_frames[10 * 3] = { 0, 0, 0, 8 * ONE, 1, 2, -ONE, 3, 4, 5, 6, 7, 70, 80, 90, 0, 11, 12, 13, 14, 15, 16, 17, 18, 19 * ONE, 20, 21, 22, 23, 24 };
static const sr_fixed_t body_times[5] = { 0, ONE / 4, ONE / 2, ONE, 3 * ONE / 2 };
static const sr_3d_animation_clip_t body_clips[BODY_CLIPS] =
{
    { .frame_times = body_times, .first_frame = 0, .frames_count = 4, .loops = true },
    { .frames_per_second = 5 * ONE, .first_frame = 4, .frames_count = 4, .loops = true },
    { .frames_per_second = 2 * ONE, .first_frame = 8, .frames_count = 2 },
};
static const sr_3d_animation_clip_t skin_clips[BODY_CLIPS] =
{
    { .frame_times = body_times, .first_frame = 6, .frames_count = 4, .loops = true },
    { .frames_per_second = 5 * ONE, .first_frame = 2, .frames_count = 4, .loops = true },
    { .frames_per_second = 2 * ONE, .first_frame = 0, .frames_count = 2 },
};
#undef ONE
static const sr_3d_prefab_animation_t animated_animations[2] =
{
    { .channels = door_channels, .frames = door_frames, .clips = door_clips, .channels_count = 7, .values_count = DOOR_VALUES, .frames_count = DOOR_FRAMES, .clips_count = DOOR_CLIPS, .node = ANIMATED_HINGE },
    { .channels = body_channels, .frames = body_frames, .clips = body_clips, .channels_count = 1, .values_count = 3, .frames_count = 10, .clips_count = BODY_CLIPS, .node = ANIMATED_GROUP },
};
// Posed, but never drawn or asked for a bone.
static const int16_t animated_skin_frames[10 * SR_3D_SKIN_BONE_SIZE] = { 0 };
static const sr_3d_skin_t animated_skin = { .frames = animated_skin_frames, .frames_count = 10, .bones_count = 1 };
static const sr_3d_mesh_t animated_mesh = { .skin = &animated_skin, .clips = skin_clips, .clips_count = BODY_CLIPS };
static const sr_3d_mesh_t* const animated_meshes[1] = { &animated_mesh };
static const sr_3d_sprite_t* const animated_sprites[1] = { &tree_sprite };

static void animated_prefab(sr_3d_prefab_t* prefab, sr_3d_node_t* nodes)
{
    const sr_3d_node_t made[ANIMATED_NODES] =
    {
        [ANIMATED_HINGE] = CHECK_GROUP('h', 0, 0),
        [ANIMATED_PANEL] = CHECK_GROUP('p', ANIMATED_HINGE, 0),
        [ANIMATED_SIGN] = CHECK_NODE('s', ANIMATED_HINGE, 0, SR_3D_NODE_KIND_SPRITE, 0, 0),
        [ANIMATED_BODY] = CHECK_NODE('b', 0, 0, SR_3D_NODE_KIND_MESH, 0, SR_3D_NODE_SKIN_POSED_BY_ANIMATION),
        [ANIMATED_TWIN] = CHECK_NODE('t', 0, 0, SR_3D_NODE_KIND_MESH, 0, SR_3D_NODE_SKIN_POSED_BY_ANIMATION),
    };
    memcpy(nodes, made, sizeof(made));
    nodes[ANIMATED_BODY].animation = 1;
    nodes[ANIMATED_TWIN].animation = 1;
    *prefab = (sr_3d_prefab_t) { .nodes = nodes, .meshes = animated_meshes, .sprites = animated_sprites, .animations = animated_animations,
        .nodes_count = ANIMATED_NODES, .meshes_count = 1, .sprites_count = 1, .animations_count = 2 };
}

static bool same_pose(const sr_3d_pose_t* a, const sr_3d_pose_t* b)
{
    return a->frame == b->frame && a->next_frame == b->next_frame && a->blend == b->blend;
}

// A door's nodes against its key frames: its values part way from one to another, the rotation
// apart.
static void expect_door(const sr_3d_world_t* world, sr_3d_world_node_handle_t instance, uint32_t from, uint32_t to, sr_fixed_t blend, const char* what)
{
    const sr_3d_world_node_t* panel = sr_3d_world_node(world, sr_3d_world_instance_node(world, instance, ANIMATED_PANEL));
    const sr_3d_world_node_t* sign = sr_3d_world_node(world, sr_3d_world_instance_node(world, instance, ANIMATED_SIGN));
    const int32_t* a = door_frames + from * DOOR_VALUES;
    const int32_t* b = door_frames + to * DOOR_VALUES;
    sr_fixed_t values[7];
    sr_3d_linear_interpolate(values, a + 5, b + 5, blend, 7);
    for (uint32_t i = 0; i < 3; ++i)
    {
        expect(panel->placement.position[i] == values[i], what);
        expect(panel->placement.scale[i] == (values[3 + i] != 0 ? values[3 + i] : 1), what);
    }
    expect(panel->fade == values[6] && sign->visible == (a[12] != 0) && sign->pickable == (a[13] != 0) && sign->frame == a[0], what);
}

// A sprite node's instance against the size it should be drawn at.
static void expect_sprite_scale(const sr_3d_world_t* world, sr_3d_world_node_handle_t node, sr_fixed_t width, sr_fixed_t height, int32_t tolerance, const char* what)
{
    sr_3d_sprite_instance_t instance;
    sr_3d_world_node_sprite_instance(world, node, &instance);
    const sr_3d_world_node_t* live = sr_3d_world_node(world, node);
    expect(instance.sprite == live->object && instance.frame == live->frame && instance.fade == 0 && instance.flags == 0, "a sprite's instance other than its node");
    expect(memcmp(instance.position, live->world.t, sizeof(instance.position)) == 0, "a sprite's instance elsewhere than its node");
    expect(abs(instance.scale[0] - width) <= tolerance && abs(instance.scale[1] - height) <= tolerance, what);
}

// What scales a sprite: its node and those above it, turned or not, and an animation of either.
static void check_sprite_sizes(void)
{
    enum { WIDTH = 32, HEIGHT = 32, MIDDLE = WIDTH / 2 };
    static const sr_3d_node_camera_t lens = { .fovy = 60 * SR_FIXED_1, .near = SR_FIXED_1 / 2, .far = 100 * SR_FIXED_1, .scope = 1 };
    static uint8_t bits[8] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
    countdown = INT32_MAX;
    sr_backbuffer_t* pixmap = sr_pixmap_create(WIDTH, HEIGHT, NULL, scene_allocator, scene_allocator);
    sr_backbuffer_t* bitmap = sr_bitmap_create(8, 8, bits, scene_allocator, scene_allocator);
    const sr_sprite_sheet_t sheet = { .image = bitmap };
    const sr_3d_sprite_t sized = { .sheet = &sheet, .size = { SR_FIXED_1, SR_FIXED_1 }, .color = SR_PIXEL_WHITE };
    const sr_3d_sprite_t label = { .sheet = &sheet, .color = SR_PIXEL_WHITE };
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    world->clear = SR_3D_SCENE_CLEAR_COLOR;
    world->camera = sr_3d_world_node_add(world, SR_3D_NODE_KIND_CAMERA, &lens, world->root);
    sr_3d_world_node(world, world->camera)->placement.position[2] = 9 * SR_FIXED_1;
    const sr_3d_world_node_handle_t group = sr_3d_world_node_add(world, SR_3D_NODE_KIND_GROUP, NULL, world->root);
    const sr_3d_world_node_handle_t sprite = sr_3d_world_node_add(world, SR_3D_NODE_KIND_SPRITE, &sized, group);
    sr_3d_placement_t* above = &sr_3d_world_node(world, group)->placement;
    sr_3d_placement_t* own = &sr_3d_world_node(world, sprite)->placement;

    // 4 across, it is drawn and picked 3 pixels off the middle, and 1 across it isn't.
    const sr_fixed_t off = SR_INT32_TO_FIXED(MIDDLE + 3);
    sr_3d_world_draw(world, pixmap, NULL);
    expect_sprite_scale(world, sprite, SR_FIXED_1, SR_FIXED_1, 0, "a sprite scaled by nothing");
    expect(((const sr_pixel_t*)sr_backbuffer_row(pixmap, MIDDLE))[MIDDLE + 3] != SR_PIXEL_WHITE && sr_3d_world_pick(world, 1, off, SR_INT32_TO_FIXED(MIDDLE), NULL) == SR_3D_WORLD_NODE_NONE, "a sprite larger than its size");
    own->scale[0] = -2 * SR_FIXED_1;
    above->scale[0] = above->scale[1] = 2 * SR_FIXED_1;
    sr_3d_world_draw(world, pixmap, NULL);
    expect_sprite_scale(world, sprite, 4 * SR_FIXED_1, 2 * SR_FIXED_1, 0, "a sprite scaled by its node and its parent");
    expect(((const sr_pixel_t*)sr_backbuffer_row(pixmap, MIDDLE))[MIDDLE + 3] == SR_PIXEL_WHITE && sr_3d_world_pick(world, 1, off, SR_INT32_TO_FIXED(MIDDLE), NULL) == sprite, "a scaled sprite not drawn or picked at its size");

    // Turned, whichever way, it is as large.
    for (int32_t degrees = 0; degrees < 360; degrees += 7)
    {
        sr_3d_quaternion_rotation(&above->rotation, SR_INT32_TO_FIXED(degrees), SR_FIXED_1, 2 * SR_FIXED_1, 3 * SR_FIXED_1);
        above->scale[2] = 2 * SR_FIXED_1;
        sr_3d_world_draw(world, pixmap, NULL);
        expect_sprite_scale(world, sprite, 4 * SR_FIXED_1, 2 * SR_FIXED_1, 6, "a turned sprite of another size");
    }

    // Too small for sr_fixed_t it is still scaled, not the size it would be without a scale.
    sr_3d_quaternion_rotation(&above->rotation, 0, SR_FIXED_1, 0, 0);
    above->scale[0] = above->scale[1] = 1;
    own->scale[0] = own->scale[1] = 1;
    sr_3d_world_draw(world, pixmap, NULL);
    expect_sprite_scale(world, sprite, 1, 1, 0, "a sprite scaled to nothing");
    expect(((const sr_pixel_t*)sr_backbuffer_row(pixmap, MIDDLE))[MIDDLE] != SR_PIXEL_WHITE, "a sprite scaled to nothing drawn");
    const sr_3d_world_node_handle_t text = sr_3d_world_node_add(world, SR_3D_NODE_KIND_SPRITE, &label, group);
    sr_3d_world_draw(world, pixmap, NULL);
    expect_sprite_scale(world, text, 0, 0, 0, "a scale for a sprite of its frame's size");
    expect(((const sr_pixel_t*)sr_backbuffer_row(pixmap, MIDDLE))[MIDDLE + 3] == SR_PIXEL_WHITE, "a sprite of its frame's size scaled");

    // Under a door's panel, whose scale is animated.
    sr_3d_node_t nodes[ANIMATED_NODES];
    sr_3d_prefab_t prefab;
    animated_prefab(&prefab, nodes);
    const sr_3d_world_node_handle_t door = sr_3d_world_instantiate(world, &prefab, world->root);
    // What it holds has nothing to draw.
    sr_3d_world_node_remove(world, sr_3d_world_instance_node(world, door, ANIMATED_SIGN));
    sr_3d_world_node(world, sr_3d_world_instance_node(world, door, ANIMATED_BODY))->scope = 0;
    sr_3d_world_node(world, sr_3d_world_instance_node(world, door, ANIMATED_TWIN))->scope = 0;
    const sr_3d_world_node_handle_t panel = sr_3d_world_instance_node(world, door, ANIMATED_PANEL);
    const sr_3d_world_node_handle_t sign = sr_3d_world_node_add(world, SR_3D_NODE_KIND_SPRITE, &sized, panel);
    sr_fixed_t least = SR_FIXED_MAX, most = 0;
    for (uint32_t step = 0; step < 16; ++step)
    {
        sr_3d_world_draw(world, pixmap, NULL);
        const sr_fixed_t* scale = sr_3d_world_node(world, panel)->placement.scale;
        const sr_fixed_t width = abs(scale[0]);
        expect_sprite_scale(world, sign, width, abs(scale[1]), 6, "a sprite's size other than its animation's");
        least = width < least ? width : least;
        most = width > most ? width : most;
        sr_3d_world_advance(world, SR_FIXED_1 / 8);
    }
    expect(most - least > SR_FIXED_1 / 8, "an animated scale that doesn't change");

    sr_3d_world_destroy(world);
    sr_backbuffer_destroy(bitmap);
    sr_backbuffer_destroy(pixmap);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

static void check_animation(void)
{
    sr_3d_node_t nodes[ANIMATED_NODES];
    sr_3d_prefab_t prefab;
    animated_prefab(&prefab, nodes);
    countdown = INT32_MAX;
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    const sr_3d_world_node_handle_t a = sr_3d_world_instantiate(world, &prefab, world->root);
    const sr_3d_world_node_handle_t b = sr_3d_world_instantiate(world, &prefab, world->root);
    const int32_t allocations = countdown;
    const sr_3d_world_node_handle_t hinge = sr_3d_world_instance_node(world, a, ANIMATED_HINGE);
    const sr_3d_world_node_handle_t panel = sr_3d_world_instance_node(world, a, ANIMATED_PANEL);
    const sr_3d_world_node_handle_t body = sr_3d_world_instance_node(world, a, ANIMATED_BODY);
    sr_3d_animator_t* animator = sr_3d_world_node_animator(world, hinge);
    expect(animator != NULL && sr_3d_world_node_animator(world, a) != NULL && sr_3d_world_node_animator(world, a) != animator
        && sr_3d_world_node_animator(world, sr_3d_world_instance_node(world, b, ANIMATED_HINGE)) != animator, "an instance without animators of its own");
    expect(sr_3d_world_node_animator(world, panel) == NULL && sr_3d_world_node_animator(world, world->root) == NULL, "an animator on a node that has none");
    if (failed) { return; }

    // A new instance is as its first clips begin. What has no channel stays the prefab's.
    expect_door(world, a, 0, 1, 0, "a new instance's door");
    expect(sr_3d_world_node(world, body)->pose.frame == 6 && sr_3d_world_node(world, body)->placement.position[0] == 0, "a new instance's body");
    expect(sr_3d_world_node(world, hinge)->placement.position[0] == 'h' * SR_FIXED_1 && sr_3d_world_node(world, hinge)->fade == 99, "a property that no channel changes");

    // Half way, a mirroring scale isn't 0, and the hinge is half of its half turn.
    sr_3d_world_advance(world, SR_FIXED_1);
    expect_door(world, a, 0, 1, SR_FIXED_1 / 2, "a door half way");
    expect(sr_3d_world_node(world, panel)->placement.scale[2] == 1, "a scale blended to 0");
    const sr_3d_quaternion_t* turn = &sr_3d_world_node(world, hinge)->placement.rotation;
    expect(abs(turn->y - 759250125) < 64 && abs(turn->w - 759250125) < 64 && turn->x == 0 && turn->z == 0, "a hinge half way");

    // One instance's clip leaves the other's. It shows at once, and the caller's change until the
    // next advance.
    sr_3d_world_node_play(world, hinge, DOOR_SHUT, 0, SR_3D_PLAY_FROM_START);
    expect_door(world, a, 2, 3, 0, "a clip not shown as it is played");
    expect_door(world, b, 0, 1, SR_FIXED_1 / 2, "a clip played on another instance");
    sr_3d_world_node(world, panel)->placement.position[0] = 123;
    sr_3d_world_advance(world, SR_FIXED_1 / 4);
    expect_door(world, a, 2, 3, SR_FIXED_1 / 4, "two instances at different times");
    expect_door(world, b, 0, 1, SR_FIXED_1 * 5 / 8, "two instances at different times");

    // A clip that ends says so once and holds its last frame, and another is played on that.
    sr_3d_world_advance(world, SR_FIXED_1);
    expect(animator->events == SR_3D_ANIMATOR_FINISHED, "a clip's end");
    expect_door(world, a, 3, 3, 0, "a clip held at its end");
    sr_3d_world_node_play(world, hinge, DOOR_OPEN, SR_FIXED_1 / 2, SR_3D_PLAY_FROM_START);
    expect_door(world, a, 3, 0, 0, "a blend as it starts");
    sr_3d_world_advance(world, SR_FIXED_1 / 8);
    expect_door(world, a, 3, 0, SR_FIXED_1 / 4, "a blend under way");
    sr_3d_world_advance(world, SR_FIXED_1 / 2);
    expect(animator->events == SR_3D_ANIMATOR_BLENDED, "a blend's end");
    expect_door(world, a, 0, 1, SR_FIXED_1 / 16, "a clip after its blend");

    // Paused and moved by hand, it shows at the next advance.
    animator->paused = true;
    sr_3d_animator_seek(animator, SR_FIXED_1 * 3 / 2);
    sr_3d_world_advance(world, 0);
    expect_door(world, a, 0, 1, SR_FIXED_1 * 3 / 4, "a paused clip put at a time");

    // A node that was removed isn't written, and one put elsewhere is, until the animator's goes.
    const sr_3d_world_node_handle_t sign = sr_3d_world_instance_node(world, a, ANIMATED_SIGN);
    const sr_3d_world_node_t* sign_place = sr_3d_world_node(world, sign);
    sr_3d_world_node_remove(world, sign);
    const uint16_t sign_frame = sign_place->frame;
    sr_3d_world_node_reparent(world, panel, world->root);
    sr_3d_world_node_play(world, hinge, DOOR_SHUT, 0, SR_3D_PLAY_FROM_START);
    expect(sign_place->frame == sign_frame, "a removed node animated");
    expect(sr_3d_world_node(world, panel)->fade == 10, "a reparented node not animated");
    sr_3d_world_node_remove(world, a);
    sr_3d_world_node(world, panel)->fade = 77;
    sr_3d_world_advance(world, SR_FIXED_1 / 2);
    expect(sr_3d_world_node(world, panel)->fade == 77, "a node animated after its animator's was removed");
    expect(countdown == allocations, "an animation that allocates");

    // Its animators are another's.
    const uint32_t chunks = world->animators.chunks_count;
    for (uint32_t i = 0; i < 100; ++i) { sr_3d_world_node_remove(world, sr_3d_world_instantiate(world, &prefab, world->root)); }
    expect(world->animators.chunks_count == chunks, "animators not used again");
    sr_3d_world_destroy(world);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

// A world's body and the skins that it poses against two animators by hand, one of the body's
// clips and one of the mesh's own, all told the same at random. One skin goes half way. With
// mesh_clips the body's animation has no clips and no channels, so it plays the mesh's.
static void check_posed_skins(uint32_t seed, bool mesh_clips)
{
    sr_3d_node_t nodes[ANIMATED_NODES];
    sr_3d_prefab_t prefab;
    animated_prefab(&prefab, nodes);
    const sr_3d_prefab_animation_t bare[2] = { animated_animations[0], { .node = ANIMATED_GROUP } };
    if (mesh_clips) { prefab.animations = bare; }
    random_state = seed;
    countdown = INT32_MAX;
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    const sr_3d_world_node_handle_t instance = sr_3d_world_instantiate(world, &prefab, world->root);
    const sr_3d_world_node_t* body = sr_3d_world_node(world, sr_3d_world_instance_node(world, instance, ANIMATED_BODY));
    const sr_3d_world_node_handle_t twin = sr_3d_world_instance_node(world, instance, ANIMATED_TWIN);
    sr_3d_animator_t* animator = sr_3d_world_node_animator(world, instance);
    sr_3d_animator_t own, skin;
    sr_3d_animator_init(&own, body_clips, BODY_CLIPS, 0);
    sr_3d_animator_init(&skin, skin_clips, BODY_CLIPS, 0);
    enum { STEPS = 4000 };
    for (uint32_t i = 0; i < STEPS && !failed; ++i)
    {
        const uint32_t action = random_below(16);
        if (action < 3)
        {
            const uint32_t clip = random_below(BODY_CLIPS);
            const sr_fixed_t blend = random_below(3) == 0 ? 0 : (sr_fixed_t)random_below(SR_FIXED_1);
            const uint32_t flags = random_below(4);
            sr_3d_world_node_play(world, instance, clip, blend, flags);
            sr_3d_animator_play(&own, clip, blend, flags);
            sr_3d_animator_play(&skin, clip, blend, flags);
        }
        else
        {
            if (action == 3) { animator->speed = own.speed = skin.speed = (sr_fixed_t)random_below(4 * SR_FIXED_1) - 2 * SR_FIXED_1; }
            if (action == 4) { animator->paused = own.paused = skin.paused = !own.paused; }
            const sr_fixed_t seconds = (sr_fixed_t)random_below(SR_FIXED_1 / 4);
            sr_3d_world_advance(world, seconds);
            sr_3d_animator_advance(&own, seconds);
            sr_3d_animator_advance(&skin, seconds);
        }
        sr_3d_pose_t pose;
        sr_3d_animator_pose(&own, &pose);
        sr_fixed_t position[3];
        sr_3d_linear_interpolate(position, body_frames + pose.frame * 3, body_frames + pose.next_frame * 3, pose.blend, 3);
        expect((mesh_clips || memcmp(position, body->placement.position, sizeof(position)) == 0) && own.events == animator->events, "an animation other than its animator's by hand");
        sr_3d_animator_pose(&skin, &pose);
        expect(same_pose(&pose, &body->pose), "a posed skin other than its mesh's own animator");
        if (i < STEPS / 2) { expect(same_pose(&pose, &sr_3d_world_node(world, twin)->pose), "a second posed skin"); }
        else if (i == STEPS / 2) { sr_3d_world_node_remove(world, twin); }
    }
    sr_3d_world_destroy(world);
}

// A door's sign, whose channels are all held, against a key frame.
static void expect_sign(const sr_3d_world_t* world, sr_3d_world_node_handle_t instance, uint32_t frame, const char* what)
{
    const sr_3d_world_node_t* sign = sr_3d_world_node(world, sr_3d_world_instance_node(world, instance, ANIMATED_SIGN));
    const int32_t* v = door_frames + frame * DOOR_VALUES;
    expect(sign->frame == v[0] && sign->visible == (v[12] != 0) && sign->pickable == (v[13] != 0), what);
}

// What is held as a blend starts past half way to the next key frame, which what is blended starts
// from: it stays as it was until the blend ends, one cut short by another too.
static void check_held_in_blend(void)
{
    sr_3d_node_t nodes[ANIMATED_NODES];
    sr_3d_prefab_t prefab;
    animated_prefab(&prefab, nodes);
    countdown = INT32_MAX;
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    const sr_3d_world_node_handle_t door = sr_3d_world_instantiate(world, &prefab, world->root);
    const sr_3d_world_node_handle_t hinge = sr_3d_world_instance_node(world, door, ANIMATED_HINGE);
    const sr_3d_world_node_t* panel = sr_3d_world_node(world, sr_3d_world_instance_node(world, door, ANIMATED_PANEL));
    sr_3d_animator_t* animator = sr_3d_world_node_animator(world, hinge);
    sr_3d_world_advance(world, SR_FIXED_1 * 3 / 2);
    expect_sign(world, door, 0, "what is held past half way to the next key frame");
    sr_3d_world_node_play(world, hinge, DOOR_SHUT, SR_FIXED_1 / 2, SR_3D_PLAY_FROM_START);
    expect_sign(world, door, 0, "what is held as a blend starts past half way");
    expect(panel->fade == 55, "a blend that starts from other than the nearest key frame");
    sr_3d_world_advance(world, SR_FIXED_1 * 3 / 8);
    expect_sign(world, door, 0, "what is held past half way through a blend");
    sr_3d_world_node_play(world, hinge, DOOR_SHUT, SR_FIXED_1 / 2, SR_3D_PLAY_FROM_START);
    expect_sign(world, door, 0, "what is held as a blend cuts another short");
    expect(panel->fade == 10, "a blend cut short past half way that another doesn't start from");
    sr_3d_world_advance(world, SR_FIXED_1 / 2);
    expect(animator->events == SR_3D_ANIMATOR_BLENDED, "the end of a blend that cut another short");
    expect_sign(world, door, 2, "what is held after a blend");

    // Backwards, it is still the key frame before the clip's time.
    animator->speed = -SR_FIXED_1;
    sr_3d_animator_seek(animator, SR_FIXED_1 * 3 / 4);
    sr_3d_world_advance(world, 0);
    expect_sign(world, door, 2, "what is held backwards");
    sr_3d_world_node_play(world, hinge, DOOR_OPEN, SR_FIXED_1 / 2, SR_3D_PLAY_FROM_START);
    expect_sign(world, door, 2, "what is held as a blend starts backwards");
    expect(panel->fade == 0, "a blend backwards that starts from other than the nearest key frame");

    // With no blend it changes at once.
    sr_3d_world_node_play(world, hinge, DOOR_OPEN, 0, SR_3D_PLAY_FROM_START);
    expect_sign(world, door, 1, "what is held as a clip is played without a blend");
    sr_3d_world_destroy(world);
}

// The clips of body_clips, as long as each, in other key frames. The sign's frame is held.
static const sr_3d_node_channel_t wave_channels[2] = { { ANIMATED_PANEL, SR_3D_NODE_CHANNEL_TRANSLATION, 0 }, { ANIMATED_SIGN, SR_3D_NODE_CHANNEL_FRAME, 0 } };
static const int32_t wave_frames[7 * 4] = { 1, 2, 3, 10, 400, 500, 600, 11, 7, 8, 9, 12, -1000, 1100, 1200, 13, 13, 14, 15, 14, 1600, -1700, 1800, 15, 19, 20, 21, 16 };
static const sr_fixed_t wave_times[3] = { 0, SR_FIXED_1 / 8, SR_FIXED_1 * 3 / 2 };
static const sr_3d_animation_clip_t wave_clips[BODY_CLIPS] =
{
    { .frame_times = wave_times, .first_frame = 0, .frames_count = 2, .loops = true },
    { .frames_per_second = SR_FIXED_1 * 5 / 2, .first_frame = 2, .frames_count = 2, .loops = true },
    { .frames_per_second = 4 * SR_FIXED_1, .first_frame = 4, .frames_count = 3 },
};

// An animator played as another is, but for its clips and the key frames that its blend holds.
static void keep_time(sr_3d_animator_t* animator, const sr_3d_animator_t* first)
{
    const sr_3d_animator_t own = *animator;
    *animator = *first;
    animator->clips = own.clips;
    animator->clips_count = own.clips_count;
    animator->blend_frame = own.blend_frame;
    animator->stepped_frame = own.stepped_frame;
}

// Two animations played on one node against an animator each by hand, all told the same at random,
// at the time of the first's. The body's, which poses a skin, is the first or the second. One
// without clips on the same node, before them, is left out.
static void check_shared_animator(uint32_t seed, bool body_first)
{
    sr_3d_node_t nodes[ANIMATED_NODES];
    sr_3d_prefab_t prefab;
    animated_prefab(&prefab, nodes);
    static const sr_3d_node_channel_t still_channels[1] = { { ANIMATED_SIGN, SR_3D_NODE_CHANNEL_FADE, 0 } };
    static const int32_t still_frames[1] = { 200 };
    const uint32_t body_index = body_first ? 1 : 2;
    sr_3d_prefab_animation_t animations[3];
    animations[0] = (sr_3d_prefab_animation_t) { .channels = still_channels, .frames = still_frames, .channels_count = 1, .values_count = 1, .frames_count = 1, .node = ANIMATED_GROUP };
    animations[body_index] = animated_animations[1];
    animations[3 - body_index] = (sr_3d_prefab_animation_t) { .channels = wave_channels, .frames = wave_frames, .clips = wave_clips, .channels_count = 2, .values_count = 4,
        .frames_count = 7, .clips_count = BODY_CLIPS, .node = ANIMATED_GROUP };
    prefab.animations = animations;
    prefab.animations_count = 3;
    nodes[ANIMATED_BODY].animation = nodes[ANIMATED_TWIN].animation = (uint16_t)body_index;
    random_state = seed;
    countdown = INT32_MAX;
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    const sr_3d_world_node_handle_t instance = sr_3d_world_instantiate(world, &prefab, world->root);
    const int32_t allocations = countdown;
    const sr_3d_world_node_t* body = sr_3d_world_node(world, sr_3d_world_instance_node(world, instance, ANIMATED_BODY));
    const sr_3d_world_node_t* panel = sr_3d_world_node(world, sr_3d_world_instance_node(world, instance, ANIMATED_PANEL));
    const sr_3d_world_node_t* sign = sr_3d_world_node(world, sr_3d_world_instance_node(world, instance, ANIMATED_SIGN));
    expect(sign->fade != 200, "an animation without clips written");
    sr_3d_animator_t* animator = sr_3d_world_node_animator(world, instance);
    expect(animator != NULL && animator->clips == animations[1].clips, "a node's animator other than its first animation's");
    if (failed) { return; }
    sr_3d_animator_t first, second, skin;
    sr_3d_animator_init(&first, animations[1].clips, BODY_CLIPS, 0);
    sr_3d_animator_init(&second, animations[2].clips, BODY_CLIPS, 0);
    sr_3d_animator_init(&skin, skin_clips, BODY_CLIPS, 0);
    for (uint32_t i = 0; i < 4000 && !failed; ++i)
    {
        const uint32_t action = random_below(16);
        if (action < 3)
        {
            const uint32_t clip = random_below(BODY_CLIPS);
            const sr_fixed_t blend = random_below(3) == 0 ? 0 : (sr_fixed_t)random_below(SR_FIXED_1);
            const uint32_t flags = random_below(4);
            sr_3d_world_node_play(world, instance, clip, blend, flags);
            sr_3d_animator_play(&first, clip, blend, flags);
            sr_3d_animator_play(&second, clip, blend, flags);
            sr_3d_animator_play(&skin, clip, blend, flags);
        }
        else
        {
            if (action == 3) { animator->speed = first.speed = (sr_fixed_t)random_below(4 * SR_FIXED_1) - 2 * SR_FIXED_1; }
            if (action == 4) { animator->paused = first.paused = !first.paused; }
            if (action == 5)
            {
                const sr_fixed_t time = (sr_fixed_t)random_below(SR_FIXED_1);
                sr_3d_animator_seek(animator, time);
                sr_3d_animator_seek(&first, time);
            }
            const sr_fixed_t seconds = (sr_fixed_t)random_below(SR_FIXED_1 / 4);
            sr_3d_world_advance(world, seconds);
            sr_3d_animator_advance(&first, seconds);
        }
        keep_time(&second, &first);
        keep_time(&skin, &first);
        sr_3d_pose_t pose;
        sr_fixed_t position[3];
        sr_3d_animator_pose(body_first ? &first : &second, &pose);
        sr_3d_linear_interpolate(position, body_frames + pose.frame * 3, body_frames + pose.next_frame * 3, pose.blend, 3);
        expect(memcmp(position, body->placement.position, sizeof(position)) == 0, "a body whose node plays two animations");
        const sr_3d_animator_t* wave = body_first ? &second : &first;
        sr_3d_animator_pose(wave, &pose);
        sr_3d_linear_interpolate(position, wave_frames + pose.frame * 4, wave_frames + pose.next_frame * 4, pose.blend, 3);
        expect(sign->frame == wave_frames[(wave->blend_duration > 0 ? wave->stepped_frame : pose.frame) * 4 + 3], "a held frame whose node plays two animations");
        expect(memcmp(position, panel->placement.position, sizeof(position)) == 0, "a panel whose node plays two animations");
        sr_3d_animator_pose(&skin, &pose);
        expect(same_pose(&pose, &body->pose), "a skin posed by one of a node's two animations");
        expect(first.events == animator->events && first.time == animator->time, "a node's animator other than its first animation's by hand");
    }
    expect(countdown == allocations, "animations of one node that allocate");

    // Both are free once their node ends, and others' again.
    sr_3d_world_node_remove(world, instance);
    for (uint32_t i = 0; i < SR_3D_WORLD_CHUNK_ANIMATORS; ++i) { expect(sr_3d_world_animator_at(world, i)->animation == NULL, "an animator kept after its node"); }
    for (uint32_t i = 0; i < 100; ++i) { sr_3d_world_node_remove(world, sr_3d_world_instantiate(world, &prefab, world->root)); }
    expect(world->animators.chunks_count == 1, "animators of one node not used again");
    sr_3d_world_destroy(world);
}

// Which clips an animation with none of its own plays.
static void check_mesh_clips(void)
{
    static const sr_3d_mesh_t still_mesh = { .skin = &animated_skin };
    static const sr_3d_mesh_t short_mesh = { .skin = &animated_skin, .clips = skin_clips + 1, .clips_count = BODY_CLIPS - 1 };
    const sr_3d_mesh_t* meshes[2] = { &short_mesh, &animated_mesh };
    sr_3d_prefab_animation_t animations[2] = { animated_animations[0], { .node = ANIMATED_GROUP } };
    sr_3d_node_t nodes[ANIMATED_NODES];
    sr_3d_prefab_t prefab;
    animated_prefab(&prefab, nodes);
    prefab.meshes = meshes;
    prefab.meshes_count = 2;
    prefab.animations = animations;
    nodes[ANIMATED_TWIN].object = 1;
    countdown = INT32_MAX;
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);

    // The first skin's, though the second has more. Each is posed by its own.
    sr_3d_world_node_handle_t instance = sr_3d_world_instantiate(world, &prefab, world->root);
    const sr_3d_animator_t* animator = sr_3d_world_node_animator(world, instance);
    expect(animator != NULL && animator->clips == short_mesh.clips && animator->clips_count == BODY_CLIPS - 1, "an animation without the first posed skin's mesh's clips");
    expect(sr_3d_world_node(world, sr_3d_world_instance_node(world, instance, ANIMATED_BODY))->pose.frame == 2 &&
        sr_3d_world_node(world, sr_3d_world_instance_node(world, instance, ANIMATED_TWIN))->pose.frame == 6, "skins not posed by their own clips");

    // None to play: a mesh without clips, channels without clips, and no skin that it poses.
    meshes[0] = &still_mesh;
    instance = sr_3d_world_instantiate(world, &prefab, world->root);
    expect(sr_3d_world_node_animator(world, instance) == NULL, "an animator of a mesh's with no clips");
    meshes[0] = &short_mesh;
    animations[1] = animated_animations[1];
    animations[1].clips = NULL;
    animations[1].clips_count = 0;
    instance = sr_3d_world_instantiate(world, &prefab, world->root);
    expect(sr_3d_world_node_animator(world, instance) == NULL, "an animator of channels with no clips");
    animations[1] = (sr_3d_prefab_animation_t) { .node = ANIMATED_GROUP };
    nodes[ANIMATED_BODY].flags = nodes[ANIMATED_TWIN].flags = 0;
    nodes[ANIMATED_BODY].animation = nodes[ANIMATED_TWIN].animation = 0;
    instance = sr_3d_world_instantiate(world, &prefab, world->root);
    expect(sr_3d_world_node_animator(world, instance) == NULL, "an animator of an animation that poses nothing");
    sr_3d_world_advance(world, SR_FIXED_1);
    sr_3d_world_destroy(world);
}

// An instance with more animators than a block holds, each allocation failing in turn: with and
// without animators before it, and room for its nodes or not.
static void check_animator_failures(void)
{
    enum { COUNT = SR_3D_WORLD_CHUNK_ANIMATORS + 4 };
    static sr_3d_node_t many_nodes[COUNT + 1];  // Animation i is node i + 1's.
    static sr_3d_prefab_animation_t many_animations[COUNT];
    static const sr_3d_node_channel_t channel = { 0, SR_3D_NODE_CHANNEL_FADE, 0 };
    static const int32_t fade = 42;
    static const sr_3d_animation_clip_t still = { .frames_per_second = SR_FIXED_1, .frames_count = 1 };
    static sr_3d_node_channel_t many_channels[COUNT];
    const sr_3d_prefab_t many = { .nodes = many_nodes, .animations = many_animations, .nodes_count = COUNT + 1, .animations_count = COUNT };
    for (uint32_t i = 0; i < COUNT; ++i)
    {
        many_nodes[i + 1] = goblin_nodes[3];
        many_channels[i] = channel;
        many_channels[i].node = (uint16_t)(i + 1);
        many_animations[i] = (sr_3d_prefab_animation_t) { .channels = &many_channels[i], .frames = &fade, .clips = &still, .channels_count = 1, .values_count = 1,
            .frames_count = 1, .clips_count = 1, .node = (uint16_t)(i + 1) };
    }
    many_animations[3].clips_count = 0; // Nothing to play: no animator.
    countdown = INT32_MAX;
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    for (uint32_t round = 0; round < 3 && !failed; ++round)
    {
        sr_3d_world_node_handle_t made = SR_3D_WORLD_NODE_NONE;
        int32_t failures = 0;
        for (; made == SR_3D_WORLD_NODE_NONE && failures < 10; ++failures)
        {
            const int32_t blocks = live_blocks;
            const uint32_t animator_chunks = world->animators.chunks_count;
            const uint32_t node_chunks = world->nodes.chunks_count;
            countdown = failures;
            made = sr_3d_world_instantiate(world, &many, world->root);
            countdown = INT32_MAX;
            if (made != SR_3D_WORLD_NODE_NONE) { break; }
            expect(blocks == live_blocks && animator_chunks == world->animators.chunks_count && node_chunks == world->nodes.chunks_count, "a failed instantiate kept memory");
        }
        expect(made != SR_3D_WORLD_NODE_NONE && failures > 0, "no allocation failed");
        for (uint32_t i = 0; i < COUNT && !failed; ++i)
        {
            const sr_3d_world_node_handle_t node = sr_3d_world_instance_node(world, made, i + 1);
            expect((sr_3d_world_node_animator(world, node) != NULL) == (i != 3) && sr_3d_world_node(world, node)->fade == (i != 3 ? 42 : 99), "animators across blocks");
        }
    }
    sr_3d_world_destroy(world);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

// Nodes' own materials: two nodes of one mesh, the first's materials animated by two animations on
// one node, which both change its second submesh's.
enum { MATERIAL_GROUP, MATERIAL_ANIMATED, MATERIAL_SHARING, MATERIAL_NODES };
enum { MATERIAL_PLAIN, MATERIAL_MOVING, MATERIAL_SUBMESHES };
#define MATERIAL_VALUES 15
#define ONE SR_FIXED_1
static const sr_3d_node_channel_t material_channels[7] =
{
    { MATERIAL_ANIMATED, SR_3D_NODE_CHANNEL_TEXCOORD_OFFSET, MATERIAL_MOVING },
    { MATERIAL_ANIMATED, SR_3D_NODE_CHANNEL_SPECULAR, MATERIAL_PLAIN },
    { MATERIAL_ANIMATED, SR_3D_NODE_CHANNEL_TEXCOORD_SCALE, MATERIAL_MOVING },
    { MATERIAL_ANIMATED, SR_3D_NODE_CHANNEL_SHININESS, MATERIAL_PLAIN },
    { MATERIAL_ANIMATED, SR_3D_NODE_CHANNEL_DIFFUSE, MATERIAL_MOVING },
    { MATERIAL_ANIMATED, SR_3D_NODE_CHANNEL_TRANSPARENCY, MATERIAL_MOVING },
    { MATERIAL_ANIMATED, SR_3D_NODE_CHANNEL_FADE, 0 },
};
static const int32_t material_frames[2 * (MATERIAL_VALUES - 2)] =
{
    0, 8 * ONE,     100, 200, 300,  ONE, -ONE,      10 * ONE,   ONE, 0, ONE / 2,    0,          20,
    ONE, 4 * ONE,   300, 100, 700,  3 * ONE, ONE,   30 * ONE,   0, ONE, ONE,        ONE / 2,    40,
};
static const sr_3d_node_channel_t emissive_channel = { MATERIAL_ANIMATED, SR_3D_NODE_CHANNEL_EMISSIVE, MATERIAL_MOVING };
static const int32_t emissive_frames[2 * 3] = { 0, ONE, 0, ONE, 0, 2 * ONE };
static const sr_3d_animation_clip_t material_clip = { .frames_per_second = ONE, .frames_count = 2 };
static const sr_3d_prefab_animation_t material_animations[2] =
{
    { .channels = material_channels, .frames = material_frames, .clips = &material_clip, .channels_count = 7, .values_count = MATERIAL_VALUES - 2, .frames_count = 2, .clips_count = 1 },
    { .channels = &emissive_channel, .frames = emissive_frames, .clips = &material_clip, .channels_count = 1, .values_count = 3, .frames_count = 2, .clips_count = 1 },
};
static const sr_3d_material_t material_shared[MATERIAL_SUBMESHES] =
{
    [MATERIAL_PLAIN] = { ORDER_AMBIENT(1.0f, 0, 0), .layer = 2 },
    [MATERIAL_MOVING] = { ORDER_AMBIENT(1.0f, 0, 0), .culling = SR_3D_CULL_NONE },
};

// The animated node's materials against the key frames, part way from the first to the second. What
// no channel changes stays the mesh's.
static void expect_materials(const sr_3d_world_t* world, sr_3d_world_node_handle_t instance, sr_fixed_t blend, const char* what)
{
    const sr_3d_world_node_handle_t node = sr_3d_world_instance_node(world, instance, MATERIAL_ANIMATED);
    const sr_3d_material_t* plain = sr_3d_world_node_material(world, node, MATERIAL_PLAIN);
    const sr_3d_material_t* moving = sr_3d_world_node_material(world, node, MATERIAL_MOVING);
    expect(plain != NULL && moving != NULL && plain != moving, what);
    if (plain == NULL || moving == NULL) { return; }
    sr_fixed_t v[MATERIAL_VALUES - 2], e[3];
    sr_3d_linear_interpolate(v, material_frames, material_frames + MATERIAL_VALUES - 2, blend, MATERIAL_VALUES - 2);
    sr_3d_linear_interpolate(e, emissive_frames, emissive_frames + 3, blend, 3);
    sr_3d_material_t right = material_shared[MATERIAL_PLAIN];
    right.specular = (sr_3d_color_t) { v[2], v[3], v[4] };
    right.shininess = v[7];
    expect(memcmp(plain, &right, sizeof(right)) == 0, what);
    right = material_shared[MATERIAL_MOVING];
    right.emissive = (sr_3d_color_t) { e[0], e[1], e[2] };
    right.diffuse = (sr_3d_color_t) { v[8], v[9], v[10] };
    right.transparency = v[11];
    right.texcoord_offset[0] = v[0];
    right.texcoord_offset[1] = v[1];
    right.texcoord_scale[0] = v[5];
    right.texcoord_scale[1] = v[6] != 0 ? v[6] : 1;
    expect(memcmp(moving, &right, sizeof(right)) == 0, what);
    expect(sr_3d_world_node(world, node)->fade == v[12], what);
}

static void check_materials(void)
{
    enum { WIDTH = 48, HEIGHT = 32 };
    sr_3d_submesh_t submeshes[MATERIAL_SUBMESHES + 1];
    for (uint32_t i = 0; i <= MATERIAL_SUBMESHES; ++i)
    {
        submeshes[i] = cube_mesh.submeshes[0];
        submeshes[i].material = i < MATERIAL_SUBMESHES ? &material_shared[i] : NULL;
    }
    sr_3d_mesh_t cube = cube_mesh;
    cube.submeshes = submeshes;
    cube.submeshes_count = MATERIAL_SUBMESHES + 1;
    // One colour all over.
    cube.vertex_colors = NULL;
    for (uint32_t i = 0; i < 3; ++i) { cube.color[i] = 255; }
    const sr_3d_mesh_t* const meshes[1] = { &cube };
    const sr_3d_node_t nodes[MATERIAL_NODES] = { [MATERIAL_ANIMATED] = CHECK_NODE('a', 0, 0, SR_3D_NODE_KIND_MESH, 0, 0), CHECK_NODE('s', 0, 0, SR_3D_NODE_KIND_MESH, 0, 0) };
    const sr_3d_prefab_t prefab = { .nodes = nodes, .meshes = meshes, .animations = material_animations, .nodes_count = MATERIAL_NODES, .meshes_count = 1, .animations_count = 2 };

    // A node given its own keeps it and leaves the others' alone.
    countdown = INT32_MAX;
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    const sr_3d_world_node_handle_t left = sr_3d_world_node_add(world, SR_3D_NODE_KIND_MESH, &cube, world->root);
    const sr_3d_world_node_handle_t right = sr_3d_world_node_add(world, SR_3D_NODE_KIND_MESH, &cube, world->root);
    const int32_t shared_blocks = live_blocks;
    // The table of blocks fails, then the block.
    for (int32_t fail = 0; fail < 2; ++fail)
    {
        countdown = fail;
        expect(sr_3d_world_node_unshare_material(world, left, MATERIAL_MOVING) == NULL, "a material copied without memory");
        expect(live_blocks == shared_blocks && world->copies.chunks_count == 0 && sr_3d_world_node_material(world, left, MATERIAL_MOVING) == NULL, "a failed copy changed the world");
    }
    countdown = INT32_MAX;
    sr_3d_material_t* own = sr_3d_world_node_unshare_material(world, left, MATERIAL_MOVING);
    expect(own != NULL && memcmp(own, &material_shared[MATERIAL_MOVING], sizeof(*own)) == 0, "a copy other than its mesh's material");
    if (own == NULL) { return; }
    own->shininess = 5;
    expect(sr_3d_world_node_unshare_material(world, left, MATERIAL_MOVING) == own && own->shininess == 5 && sr_3d_world_node_material(world, left, MATERIAL_MOVING) == own, "a material copied again");
    expect(sr_3d_world_node_material(world, left, MATERIAL_PLAIN) == NULL && sr_3d_world_node_material(world, right, MATERIAL_MOVING) == NULL, "a copy that wasn't asked for");

    // What is drawn: the left cube alone changes colour, then alone disappears.
    static const sr_3d_node_camera_t lens = { .fovy = 60 * SR_FIXED_1, .near = SR_FIXED_1 / 2, .far = 100 * SR_FIXED_1, .scope = 1 };
    sr_backbuffer_t* pixmap = sr_pixmap_create(WIDTH, HEIGHT, NULL, scene_allocator, scene_allocator);
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(WIDTH, HEIGHT, scene_allocator);
    world->camera = sr_3d_world_node_add(world, SR_3D_NODE_KIND_CAMERA, &lens, world->root);
    world->clear = SR_3D_SCENE_CLEAR_COLOR;
    world->background_color[2] = 255;
    sr_3d_world_node(world, world->camera)->placement.position[2] = 6 * SR_FIXED_1;
    sr_3d_world_node(world, left)->placement.position[0] = -2 * SR_FIXED_1;
    sr_3d_world_node(world, right)->placement.position[0] = 2 * SR_FIXED_1;
    sr_3d_material_t* plain = sr_3d_world_node_unshare_material(world, left, MATERIAL_PLAIN);
    const sr_pixel_t* row = (const sr_pixel_t*)sr_backbuffer_row(pixmap, HEIGHT / 2);
    sr_3d_world_draw(world, pixmap, z_buffer);
    const sr_pixel_t red = row[WIDTH * 3 / 4];
    expect(red != SR_PIXEL_BLUE && row[WIDTH / 4] == red, "copies drawn other than their mesh's");
    own->emissive = plain->emissive = (sr_3d_color_t) { 0, SR_FIXED_1, 0 };
    sr_3d_world_draw(world, pixmap, z_buffer);
    expect(row[WIDTH * 3 / 4] == red && row[WIDTH / 4] != red && row[WIDTH / 4] != SR_PIXEL_BLUE, "a copy's colour not drawn, or drawn on another node");
    own->transparency = plain->transparency = SR_FIXED_1;
    sr_3d_world_draw(world, pixmap, z_buffer);
    expect(row[WIDTH * 3 / 4] == red && row[WIDTH / 4] == SR_PIXEL_BLUE, "a copy's transparency not drawn");
    sr_3d_z_buffer_destroy(z_buffer);
    sr_backbuffer_destroy(pixmap);

    // Animated: an instance has its first key frame's, its other node none, and no two share them.
    const sr_3d_world_node_handle_t a = sr_3d_world_instantiate(world, &prefab, world->root);
    const sr_3d_world_node_handle_t b = sr_3d_world_instantiate(world, &prefab, world->root);
    expect_materials(world, a, 0, "a new instance's materials");
    expect(sr_3d_world_node_material(world, sr_3d_world_instance_node(world, a, MATERIAL_SHARING), MATERIAL_MOVING) == NULL, "a node copied that isn't animated");
    sr_3d_world_node_animator(world, b)->paused = true;
    const int32_t allocations = countdown;
    sr_3d_world_advance(world, SR_FIXED_1 / 2);
    expect_materials(world, a, SR_FIXED_1 / 2, "materials half way, a scale blended to 0");
    expect_materials(world, b, 0, "a paused instance's materials");
    sr_3d_world_advance(world, SR_FIXED_1);
    expect_materials(world, a, SR_FIXED_1, "materials at a clip's end");
    // The game's change to what no channel changes stays.
    const sr_3d_world_node_handle_t animated = sr_3d_world_instance_node(world, a, MATERIAL_ANIMATED);
    sr_3d_material_t* moving = sr_3d_world_node_unshare_material(world, animated, MATERIAL_MOVING);
    moving->layer = -7;
    moving->transparency = 1;
    sr_3d_world_advance(world, 0);
    expect(moving->layer == -7 && moving->transparency == SR_FIXED_1 / 2, "an animated material's other fields");
    expect(countdown == allocations && own->shininess == 5, "an animation that allocates, or copies that moved");

    // A removed node's are another's, as its mesh has them.
    sr_3d_world_node_remove(world, animated);
    sr_3d_world_advance(world, SR_FIXED_1 / 2);
    sr_3d_world_node_remove(world, a);
    const uint32_t chunks = world->copies.chunks_count;
    for (uint32_t i = 0; i < 100; ++i) { sr_3d_world_node_remove(world, sr_3d_world_instantiate(world, &prefab, world->root)); }
    expect(world->copies.chunks_count == chunks, "copies not used again");
    expect(own->shininess == 5 && memcmp(sr_3d_world_node_unshare_material(world, right, MATERIAL_MOVING), &material_shared[MATERIAL_MOVING], sizeof(*own)) == 0, "a copy left as another's");

    // An instance that fails, its animators, copies or nodes, keeps nothing.
    uint32_t failures = 0;
    for (uint32_t made = 0; made < 40 && !failed; ++made)
    {
        const uint32_t before[3] = { world->animators.chunks_count, world->copies.chunks_count, world->nodes.chunks_count };
        for (int32_t fail = 0; fail < 10; ++fail)
        {
            const int32_t blocks = live_blocks;
            countdown = fail;
            const sr_3d_world_node_handle_t instance = sr_3d_world_instantiate(world, &prefab, world->root);
            countdown = INT32_MAX;
            if (instance != SR_3D_WORLD_NODE_NONE)
            {
                expect_materials(world, instance, 0, "an instance made after a failure");
                break;
            }
            ++failures;
            expect(live_blocks == blocks && before[0] == world->animators.chunks_count && before[1] == world->copies.chunks_count && before[2] == world->nodes.chunks_count,
                "a failed instantiate kept memory");
        }
    }
    expect(failures > 0, "no allocation failed");
    sr_3d_world_destroy(world);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

// Stepped channels: a node's own properties and its material's, beside a blended one, in clips of
// key frames 0 to 1 and of 2 alone.
#define STEPPED_VALUES 15
static const sr_3d_node_channel_t stepped_channels[7] =
{
    { 1, SR_3D_NODE_CHANNEL_TRANSLATION | SR_3D_NODE_CHANNEL_STEPPED, 0 },
    { 1, SR_3D_NODE_CHANNEL_ROTATION | SR_3D_NODE_CHANNEL_STEPPED, 0 },
    { 1, SR_3D_NODE_CHANNEL_SCALE | SR_3D_NODE_CHANNEL_STEPPED, 0 },
    { 1, SR_3D_NODE_CHANNEL_FADE | SR_3D_NODE_CHANNEL_STEPPED, 0 },
    { 1, SR_3D_NODE_CHANNEL_VISIBLE | SR_3D_NODE_CHANNEL_STEPPED, 0 },
    { 1, SR_3D_NODE_CHANNEL_TEXCOORD_OFFSET | SR_3D_NODE_CHANNEL_STEPPED, 0 },
    { 1, SR_3D_NODE_CHANNEL_SHININESS, 0 },
};
static const int32_t stepped_frames[3 * STEPPED_VALUES] =
{
    0, ONE, 0,      0, 0, 0, SR_3D_QUATERNION_ONE,  ONE, ONE, ONE,          10,     1,  0, 0,           0,
    8 * ONE, 0, 0,  0, SR_3D_QUATERNION_ONE, 0, 0,  2 * ONE, ONE, -ONE,     200,    0,  ONE / 4, 0,     8 * ONE,
    0, 0, 4 * ONE,  SR_3D_QUATERNION_ONE, 0, 0, 0,  ONE, 3 * ONE, ONE,      90,     1,  0, ONE / 2,     4 * ONE,
};

// The node as a key frame has it, but for its shininess, which is blended.
static void expect_stepped(const sr_3d_world_t* world, sr_3d_world_node_handle_t node, uint32_t frame, sr_fixed_t shininess, const char* what)
{
    const int32_t* v = stepped_frames + frame * STEPPED_VALUES;
    const sr_3d_world_node_t* live = sr_3d_world_node(world, node);
    const sr_3d_material_t* material = sr_3d_world_node_material(world, node, 0);
    expect(memcmp(live->placement.position, v, 3 * sizeof(*v)) == 0, what);
    expect(live->placement.rotation.x == v[3] && live->placement.rotation.y == v[4] && live->placement.rotation.z == v[5] && live->placement.rotation.w == v[6], what);
    expect(memcmp(live->placement.scale, v + 7, 3 * sizeof(*v)) == 0, what);
    expect(live->fade == v[10] && live->visible == (v[11] != 0), what);
    expect(material != NULL && memcmp(material->texcoord_offset, v + 12, 2 * sizeof(*v)) == 0 && material->shininess == shininess, what);
}

static void check_stepped(void)
{
    static const sr_3d_animation_clip_t stepped_clips[2] = { { .frames_per_second = ONE, .frames_count = 2 }, { .frames_per_second = ONE, .first_frame = 2, .frames_count = 1 } };
    static const sr_3d_prefab_animation_t animation = { .channels = stepped_channels, .frames = stepped_frames, .clips = stepped_clips,
        .channels_count = 7, .values_count = STEPPED_VALUES, .frames_count = 3, .clips_count = 2, .node = 1 };
    sr_3d_submesh_t submesh = cube_mesh.submeshes[0];
    submesh.material = &material_shared[MATERIAL_PLAIN];
    sr_3d_mesh_t cube = cube_mesh;
    cube.submeshes = &submesh;
    cube.submeshes_count = 1;
    const sr_3d_mesh_t* const meshes[1] = { &cube };
    const sr_3d_node_t nodes[2] = { [1] = CHECK_NODE('a', 0, 0, SR_3D_NODE_KIND_MESH, 0, 0) };
    const sr_3d_prefab_t prefab = { .nodes = nodes, .meshes = meshes, .animations = &animation, .nodes_count = 2, .meshes_count = 1, .animations_count = 1 };

    countdown = INT32_MAX;
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    const sr_3d_world_node_handle_t node = sr_3d_world_instance_node(world, sr_3d_world_instantiate(world, &prefab, world->root), 1);
    expect_stepped(world, node, 0, 0, "a new instance's stepped channels");
    sr_3d_world_advance(world, ONE * 3 / 4);
    expect_stepped(world, node, 0, 6 * ONE, "stepped channels held until the next key frame");
    sr_3d_world_advance(world, ONE / 4);
    expect_stepped(world, node, 1, 8 * ONE, "stepped channels at the next key frame");
    // Into another clip: held at the nearest key frame until the blend ends.
    sr_3d_world_node_play(world, node, 1, ONE, SR_3D_PLAY_FROM_START);
    sr_3d_world_advance(world, ONE / 2);
    expect_stepped(world, node, 1, 6 * ONE, "stepped channels while one clip blends into another");
    sr_3d_world_advance(world, ONE / 2);
    expect_stepped(world, node, 2, 4 * ONE, "stepped channels after a blend");
    sr_3d_world_destroy(world);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

// Nodes' own lights and cameras: a prefab with a box, a sun and an orthographic camera that a clip
// changes, and a perspective one whose planes alone it does. The second light shares the sun's.
enum { HELD_GROUP, HELD_BOX, HELD_SUN, HELD_SHARING, HELD_FLAT, HELD_DEEP, HELD_NODES };
enum { HELD_CAMERA_FLAT, HELD_CAMERA_DEEP, HELD_CAMERAS };
#define HELD_VALUES 8
static const sr_3d_node_channel_t held_channels[4] =
{
    { HELD_FLAT, SR_3D_NODE_CHANNEL_CAMERA_PLANES, 0 },
    { HELD_SUN, SR_3D_NODE_CHANNEL_LIGHT_COLOR, 0 },
    { HELD_FLAT, SR_3D_NODE_CHANNEL_CAMERA_FOVY, 0 },
    { HELD_DEEP, SR_3D_NODE_CHANNEL_CAMERA_PLANES, 0 },
};
// Half way, the flat camera's planes round to closer than 1/64, which is kept.
static const int32_t held_frames[2 * HELD_VALUES] =
{
    ONE, ONE + ONE / 64,            ONE, 0, ONE / 2,    6 * ONE,    ONE / 2, 50 * ONE,
    2 * ONE + 1, 2 * ONE + ONE / 64 + 1,    0, 3 * ONE, -ONE,   3 * ONE,    ONE, 100 * ONE,
};
static const sr_3d_prefab_animation_t held_animation = { .channels = held_channels, .frames = held_frames, .clips = &material_clip,
    .channels_count = 4, .values_count = HELD_VALUES, .frames_count = 2, .clips_count = 1 };
static const sr_3d_node_light_t held_lights[1] = { { .color = { 9 * ONE, 9 * ONE, 9 * ONE }, .attenuation = { ONE, 2, 3 }, .scope = 3, .type = SR_3D_NODE_LIGHT_DIRECTIONAL } };
static const sr_3d_node_camera_t held_cameras[HELD_CAMERAS] =
{
    [HELD_CAMERA_FLAT] = { .fovy = 4 * ONE, .near = 0, .far = 90 * ONE, .scope = 5, .type = SR_3D_PROJECTION_ORTHOGRAPHIC },
    [HELD_CAMERA_DEEP] = { .fovy = 45 * ONE, .near = ONE, .far = 80 * ONE },
};

// An instance's lights and cameras against the key frames, part way from the first to the second.
static void expect_held(const sr_3d_world_t* world, sr_3d_world_node_handle_t instance, sr_fixed_t blend, const char* what)
{
    sr_fixed_t v[HELD_VALUES];
    sr_3d_linear_interpolate(v, held_frames, held_frames + HELD_VALUES, blend, HELD_VALUES);
    const void* held[HELD_NODES];
    for (uint32_t i = 1; i < HELD_NODES; ++i) { held[i] = sr_3d_world_node(world, sr_3d_world_instance_node(world, instance, i))->object; }
    sr_3d_node_light_t sun = held_lights[0];
    sun.color = (sr_3d_color_t) { v[2], v[3], v[4] };
    sr_3d_node_camera_t flat = held_cameras[HELD_CAMERA_FLAT], deep = held_cameras[HELD_CAMERA_DEEP];
    flat.near = v[0];
    flat.far = v[1] - v[0] < ONE / 64 ? v[0] + ONE / 64 : v[1];
    flat.fovy = v[5];
    deep.near = v[6];
    deep.far = v[7];
    expect(memcmp(held[HELD_SUN], &sun, sizeof(sun)) == 0 && memcmp(held[HELD_FLAT], &flat, sizeof(flat)) == 0 && memcmp(held[HELD_DEEP], &deep, sizeof(deep)) == 0, what);
    expect(held[HELD_SHARING] == &held_lights[0], "a light copied that isn't animated");
}

static void check_held(void)
{
    enum { WIDTH = 48, HEIGHT = 32 };
    const sr_3d_mesh_t* const meshes[1] = { &cube_mesh };
    const sr_3d_node_t nodes[HELD_NODES] =
    {
        [HELD_BOX] = { .kind = SR_3D_NODE_KIND_MESH },
        [HELD_SUN] = { .kind = SR_3D_NODE_KIND_LIGHT },
        [HELD_SHARING] = { .kind = SR_3D_NODE_KIND_LIGHT, .flags = SR_3D_NODE_HIDDEN },
        [HELD_FLAT] = { .kind = SR_3D_NODE_KIND_CAMERA, .object = HELD_CAMERA_FLAT },
        [HELD_DEEP] = { .kind = SR_3D_NODE_KIND_CAMERA, .object = HELD_CAMERA_DEEP, .placement.position[2] = 6 * ONE },
    };
    const sr_3d_prefab_t prefab = { .nodes = nodes, .meshes = meshes, .cameras = held_cameras, .lights = held_lights, .animations = &held_animation,
        .nodes_count = HELD_NODES, .meshes_count = 1, .cameras_count = HELD_CAMERAS, .lights_count = 1, .animations_count = 1 };

    countdown = INT32_MAX;
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    const sr_3d_world_node_handle_t lamp = sr_3d_world_node_add(world, SR_3D_NODE_KIND_LIGHT, &held_lights[0], world->root);
    const sr_3d_world_node_handle_t eye = sr_3d_world_node_add(world, SR_3D_NODE_KIND_CAMERA, &held_cameras[HELD_CAMERA_DEEP], world->root);
    const int32_t shared_blocks = live_blocks;
    for (int32_t fail = 0; fail < 2; ++fail)
    {
        countdown = fail;
        expect(sr_3d_world_node_unshare_light(world, lamp) == NULL, "a light copied without memory");
        countdown = fail;
        expect(sr_3d_world_node_unshare_camera(world, eye) == NULL, "a camera copied without memory");
        expect(live_blocks == shared_blocks && world->copies.chunks_count == 0 && sr_3d_world_node(world, lamp)->object == &held_lights[0]
            && sr_3d_world_node(world, eye)->object == &held_cameras[HELD_CAMERA_DEEP], "a failed copy of a light or a camera changed the world");
    }
    countdown = INT32_MAX;
    sr_3d_node_light_t* own = sr_3d_world_node_unshare_light(world, lamp);
    sr_3d_node_camera_t* lens = sr_3d_world_node_unshare_camera(world, eye);
    if (own == NULL || lens == NULL)
    {
        expect(false, "a light or a camera not copied");
        return;
    }
    expect(memcmp(own, &held_lights[0], sizeof(*own)) == 0 && memcmp(lens, &held_cameras[HELD_CAMERA_DEEP], sizeof(*lens)) == 0, "a copy other than its node's light or camera");
    expect(sr_3d_world_node(world, lamp)->object == own && sr_3d_world_node(world, eye)->object == lens, "a copy that its node doesn't hold");
    own->color.r = 5;
    lens->fovy = 30 * ONE;
    expect(sr_3d_world_node_unshare_light(world, lamp) == own && own->color.r == 5 && sr_3d_world_node_unshare_camera(world, eye) == lens && lens->fovy == 30 * ONE, "a light or a camera copied again");

    // Animated, each instance with its own.
    const sr_3d_world_node_handle_t a = sr_3d_world_instantiate(world, &prefab, world->root);
    const sr_3d_world_node_handle_t b = sr_3d_world_instantiate(world, &prefab, world->root);
    expect_held(world, a, 0, "a new instance's lights and cameras");
    sr_3d_world_node_animator(world, b)->paused = true;
    const int32_t allocations = countdown;
    sr_3d_world_advance(world, ONE / 2);
    expect_held(world, a, ONE / 2, "lights and cameras half way");
    expect_held(world, b, 0, "a paused instance's lights and cameras");
    for (sr_fixed_t t = 0; t < ONE / 2; t += 37) { sr_3d_world_advance(world, 37); }
    sr_3d_world_advance(world, ONE);
    expect_held(world, a, ONE, "lights and cameras at a clip's end");
    expect(countdown == allocations && own->color.r == 5, "an animation of lights that allocates, or copies that moved");

    // What is drawn is as with lights and cameras given by hand, through each camera.
    sr_3d_world_node_remove(world, lamp);
    sr_3d_world_node_remove(world, b);
    sr_backbuffer_t* pixmaps[2];
    for (uint32_t i = 0; i < 2; ++i) { pixmaps[i] = sr_pixmap_create(WIDTH, HEIGHT, NULL, scene_allocator, scene_allocator); }
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(WIDTH, HEIGHT, scene_allocator);
    world->clear = SR_3D_SCENE_CLEAR_COLOR;
    sr_3d_world_node(world, sr_3d_world_instance_node(world, a, HELD_FLAT))->placement.position[2] = 3 * ONE;
    for (uint32_t camera = HELD_FLAT; camera <= HELD_DEEP; ++camera)
    {
        uint32_t differ = 0;
        for (uint32_t i = 0; i < 2; ++i)
        {
            sr_3d_world_node_play(world, a, 0, 0, SR_3D_PLAY_FROM_START);
            sr_3d_world_advance(world, ONE / 4);
            sr_3d_node_light_t sun = *(const sr_3d_node_light_t*)sr_3d_world_node(world, sr_3d_world_instance_node(world, a, HELD_SUN))->object;
            sr_3d_node_camera_t held = *(const sr_3d_node_camera_t*)sr_3d_world_node(world, sr_3d_world_instance_node(world, a, camera))->object;
            if (i == 0)
            {
                world->camera = sr_3d_world_instance_node(world, a, camera);
                sr_3d_world_draw(world, pixmaps[0], z_buffer);
                continue;
            }
            sr_3d_world_t* hand = sr_3d_world_create(NULL, scene_allocator);
            hand->clear = SR_3D_SCENE_CLEAR_COLOR;
            sr_3d_world_node_add(hand, SR_3D_NODE_KIND_MESH, &cube_mesh, hand->root);
            sr_3d_world_node_add(hand, SR_3D_NODE_KIND_LIGHT, &sun, hand->root);
            hand->camera = sr_3d_world_node_add(hand, SR_3D_NODE_KIND_CAMERA, &held, hand->root);
            sr_3d_world_node(hand, hand->camera)->placement = sr_3d_world_node(world, world->camera)->placement;
            sr_3d_world_draw(hand, pixmaps[1], z_buffer);
            sr_3d_world_destroy(hand);
        }
        uint32_t drawn = 0;
        for (int32_t y = 0; y < HEIGHT; ++y)
        {
            const sr_pixel_t* rows[2] = { (const sr_pixel_t*)sr_backbuffer_row(pixmaps[0], y), (const sr_pixel_t*)sr_backbuffer_row(pixmaps[1], y) };
            for (int32_t x = 0; x < WIDTH; ++x)
            {
                differ += rows[0][x] != rows[1][x] ? 1 : 0;
                drawn += rows[0][x] != 0 ? 1 : 0;
            }
        }
        expect(differ == 0 && drawn > 20, camera == HELD_FLAT ? "an animated orthographic camera or light drawn otherwise" : "an animated perspective camera or light drawn otherwise");
    }
    sr_3d_z_buffer_destroy(z_buffer);
    for (uint32_t i = 0; i < 2; ++i) { sr_backbuffer_destroy(pixmaps[i]); }

    // A removed node's copy is used again, and what else is animated carries on.
    sr_3d_world_node_remove(world, sr_3d_world_instance_node(world, a, HELD_SUN));
    sr_3d_world_advance(world, ONE / 4);
    sr_3d_world_node_remove(world, a);
    const uint32_t chunks = world->copies.chunks_count;
    for (uint32_t i = 0; i < 100; ++i) { sr_3d_world_node_remove(world, sr_3d_world_instantiate(world, &prefab, world->root)); }
    expect(world->copies.chunks_count == chunks && lens->fovy == 30 * ONE, "lights' and cameras' copies not used again");
    sr_3d_world_destroy(world);
    expect(live_blocks == 0, "a destroyed world left lights or cameras allocated");
}

// Particle nodes: when they are born, where and how many, that hiding empties a system and showing
// starts it again, that what allocates is all or nothing and used again, their channels, and that
// what is drawn is what sr_3d_draw_sprites() draws of them in their place in the order.

enum { EMITTING_GROUP, EMITTING_PIVOT, EMITTING_FIRE, EMITTING_POP, EMITTING_NODES };
#define EMITTING_VALUES 6

static sr_pixel_t emitting_pixels[4];
static sr_backbuffer_t emitting_image = { .buffer = (uint8_t*)emitting_pixels, .width = 2, .height = 2, .pitch = 2 * sizeof(sr_pixel_t), .scissor_x1 = 1, .scissor_y1 = 1,
    .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external) };
static const sr_sprite_sheet_t emitting_sheet = { .image = &emitting_image };
static const sr_3d_sprite_t emitting_sprite = { .sheet = &emitting_sheet, .size = { ONE / 2, ONE / 2 }, .compositing = SR_3D_DEPTH_WRITE_OFF | SR_3D_BLEND_ADD };
static const sr_3d_node_particles_t emitting_particles[2] =
{
    { .emitter = { .sprite = &emitting_sprite, .rate = 10 * ONE, .lifetime = ONE, .velocity = { ONE, 0, 0 } } },
    { .emitter = { .sprite = &emitting_sprite, .lifetime = ONE, .position_variation = { ONE, ONE, 0 }, .fade_birth = 40, .fade_death = 200 }, .burst = 7 },
};
static const sr_3d_node_t emitting_nodes[EMITTING_NODES] =
{
    [EMITTING_PIVOT] = { .placement.position = { 0, 2 * ONE, 0 } },
    [EMITTING_FIRE] = { .placement.position = { 0, ONE, 0 }, .parent = EMITTING_PIVOT, .kind = SR_3D_NODE_KIND_PARTICLES },
    [EMITTING_POP] = { .parent = EMITTING_PIVOT, .object = 1, .kind = SR_3D_NODE_KIND_PARTICLES },
};
static const sr_3d_node_channel_t emitting_channels[3] =
{
    { EMITTING_FIRE, SR_3D_NODE_CHANNEL_PARTICLES_RATE, 0 },
    { EMITTING_FIRE, SR_3D_NODE_CHANNEL_PARTICLES_VELOCITY, 0 },
    { EMITTING_FIRE, SR_3D_NODE_CHANNEL_PARTICLES_SCALES | SR_3D_NODE_CHANNEL_STEPPED, 0 },
};
static const int32_t emitting_frames[2 * EMITTING_VALUES] = { 10 * ONE, ONE, 0, 0, ONE, 2 * ONE, 20 * ONE, 0, 4 * ONE, 0, 3 * ONE, 0 };
static const sr_3d_prefab_animation_t emitting_animation = { .channels = emitting_channels, .frames = emitting_frames, .clips = &material_clip,
    .channels_count = 3, .values_count = EMITTING_VALUES, .frames_count = 2, .clips_count = 1 };
static const sr_3d_prefab_t emitting_prefab = { .nodes = emitting_nodes, .particles = emitting_particles, .nodes_count = EMITTING_NODES, .particles_count = 2 };

static void check_particle_nodes(void)
{
    enum { WIDTH = 64, HEIGHT = 48 };
    countdown = INT32_MAX;
    sr_3d_world_t* world = sr_3d_world_create(NULL, scene_allocator);
    // An instance that can't be allocated leaves the world as it was: with nothing free, then with
    // the nodes free and the systems not.
    sr_3d_world_node_handle_t instance = SR_3D_WORLD_NODE_NONE;
    for (int32_t allocation = 0; allocation < 4; ++allocation)
    {
        const sr_3d_world_t before = *world;
        const int32_t blocks = live_blocks;
        countdown = allocation;
        expect(sr_3d_world_instantiate(world, &emitting_prefab, world->root) == SR_3D_WORLD_NODE_NONE && live_blocks == blocks && memcmp(&before, world, sizeof(before)) == 0,
            "a failed instance of particles changed the world");
        countdown = allocation;
        expect(allocation == 3 || (sr_3d_world_node_add(world, SR_3D_NODE_KIND_PARTICLES, &emitting_particles[0], world->root) == SR_3D_WORLD_NODE_NONE && live_blocks == blocks),
            "a failed node of particles changed the world");
    }
    countdown = INT32_MAX;
    instance = sr_3d_world_instantiate(world, &emitting_prefab, world->root);
    if (instance == SR_3D_WORLD_NODE_NONE)
    {
        expect(false, "no instance of particles");
        return;
    }
    const sr_3d_world_node_handle_t fire = sr_3d_world_instance_node(world, instance, EMITTING_FIRE);
    const sr_3d_world_node_handle_t pop = sr_3d_world_instance_node(world, instance, EMITTING_POP);
    sr_3d_particles_t* burning = sr_3d_world_node_particles(world, fire);
    sr_3d_particles_t* popping = sr_3d_world_node_particles(world, pop);
    expect(burning->capacity == 10 && popping->capacity == 7 && burning->count == 0 && popping->count == 0, "a capacity other than the rate and burst need, or born too soon");

    // Placed after it is made, the burst is where it was placed.
    sr_3d_world_node(world, instance)->placement.position[0] = 5 * ONE;
    const int32_t allocations = countdown;
    sr_3d_world_advance(world, ONE / 2);
    expect(popping->count == 7 && burning->count == 5, "other births than the burst and the rate");
    for (uint32_t i = 0; i < popping->count; ++i)
    {
        const sr_fixed_t* position = popping->sprites[i].position;
        expect(position[0] >= 4 * ONE && position[0] <= 6 * ONE && position[1] >= ONE && position[1] <= 3 * ONE, "a burst other than at its node");
    }
    expect(burning->sprites[burning->count - 1].position[1] == 3 * ONE && burning->sprites[0].position[0] > 5 * ONE, "births other than at their node");
    sr_3d_world_advance(world, ONE / 4);
    expect(popping->count == 7, "a burst born twice");
    // The game's own, at the node's place at the time.
    sr_3d_world_advance(world, ONE);
    expect(popping->count == 0, "a burst that lives on");
    sr_3d_world_node(world, instance)->placement.position[0] = -5 * ONE;
    sr_3d_world_node_burst(world, pop, 100);
    expect(popping->count == 7 && popping->sprites[0].position[0] <= -4 * ONE, "a burst of the game's past the capacity, or at the node's last place");

    // Hidden by an ancestor, it is emptied. Shown, it starts again.
    sr_3d_world_node_t* pivot = sr_3d_world_node(world, sr_3d_world_instance_node(world, instance, EMITTING_PIVOT));
    pivot->visible = false;
    sr_3d_world_advance(world, ONE / 2);
    expect(popping->count == 0 && burning->count == 0, "a hidden node's particles");
    pivot->visible = true;
    sr_3d_world_advance(world, ONE / 2);
    expect(popping->count == 7 && burning->count == 5, "a node shown again that doesn't start again");

    // Taken out of what is removed, what is alive lives on where it is.
    sr_3d_world_node_reparent(world, fire, world->root, .in_place = true);
    burning->emitter.rate = 0;
    const sr_fixed_t height = burning->sprites[0].position[1];
    sr_3d_world_node_remove(world, instance);
    sr_3d_world_advance(world, ONE / 4);
    expect(sr_3d_world_node(world, fire) != NULL && burning->count > 0 && burning->count <= 5 && burning->sprites[0].position[1] == height, "particles gone with what their node was taken out of");
    sr_3d_world_advance(world, ONE);
    expect(burning->count == 0 && countdown == allocations, "a stopped fire that burns on, or an allocation as particles move");
    sr_3d_world_node_remove(world, fire);

    // Removed nodes' systems serve new ones, each as if made anew and with random numbers of its own.
    const int32_t blocks = live_blocks;
    sr_fixed_t last = 0;
    for (uint32_t i = 0; i < 50; ++i)
    {
        instance = sr_3d_world_instantiate(world, &emitting_prefab, world->root);
        sr_3d_world_advance(world, ONE / 2);
        const sr_3d_particles_t* again = sr_3d_world_node_particles(world, sr_3d_world_instance_node(world, instance, EMITTING_POP));
        expect(again->count == 7 && again->capacity == 7 && again->sprites[0].position[0] != last, "a system used again other than as made anew");
        expect(sr_3d_world_node_particles(world, sr_3d_world_instance_node(world, instance, EMITTING_FIRE))->count == 5, "a fire used again other than as made anew");
        last = again->sprites[0].position[0];
        sr_3d_world_node_remove(world, instance);
    }
    expect(live_blocks == blocks, "particle systems not used again");

    // Channels, blended and stepped.
    sr_3d_prefab_t animated = emitting_prefab;
    animated.animations = &emitting_animation;
    animated.animations_count = 1;
    instance = sr_3d_world_instantiate(world, &animated, world->root);
    const sr_3d_particles_emitter_t* emitter = &sr_3d_world_node_particles(world, sr_3d_world_instance_node(world, instance, EMITTING_FIRE))->emitter;
    expect(emitter->rate == 10 * ONE && emitter->velocity[0] == ONE && emitter->scale_death == 2 * ONE, "a new instance's emitter");
    sr_3d_world_advance(world, ONE / 2);
    expect(emitter->rate == 15 * ONE && emitter->velocity[0] == ONE / 2 && emitter->velocity[1] == 2 * ONE && emitter->scale_birth == ONE, "an emitter half way");
    sr_3d_world_advance(world, ONE);
    expect(emitter->rate == 20 * ONE && emitter->velocity[1] == 4 * ONE && emitter->scale_birth == 3 * ONE && emitter->scale_death == 0, "an emitter at a clip's end");
    expect(world->copies.chunks_count == 0, "a copy made for an emitter, which is a node's own");
    sr_3d_world_node_remove(world, instance);

    // Drawn as by hand: two systems around a cube, each as it is, then faded and scaled.
    for (uint32_t i = 0; i < 4; ++i) { emitting_pixels[i] = sr_pack_pixel(90, 60, 30); }
    sr_backbuffer_t* pixmaps[2];
    for (uint32_t i = 0; i < 2; ++i) { pixmaps[i] = sr_pixmap_create(WIDTH, HEIGHT, NULL, scene_allocator, scene_allocator); }
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(WIDTH, HEIGHT, scene_allocator);
    static const sr_3d_node_camera_t lens = { .fovy = 60 * ONE, .near = ONE, .far = 100 * ONE };
    world->clear = SR_3D_SCENE_CLEAR_COLOR;
    world->camera = sr_3d_world_node_add(world, SR_3D_NODE_KIND_CAMERA, &lens, world->root);
    sr_3d_world_node(world, world->camera)->placement.position[2] = 6 * ONE;
    sr_3d_world_node_add(world, SR_3D_NODE_KIND_MESH, &cube_mesh, world->root);
    sr_3d_world_node_handle_t pops[2];
    for (uint32_t i = 0; i < 2; ++i)
    {
        pops[i] = sr_3d_world_node_add(world, SR_3D_NODE_KIND_PARTICLES, &emitting_particles[1], world->root);
        sr_3d_world_node(world, pops[i])->placement.position[2] = i == 0 ? 2 * ONE : -2 * ONE;
    }
    sr_3d_world_advance(world, 0);
    sr_3d_world_advance(world, ONE / 3);
    for (uint32_t pass = 0; pass < 2; ++pass)
    {
        const uint32_t alpha = pass == 0 ? 255 : 128;
        sr_3d_world_node_t* near = sr_3d_world_node(world, pops[0]);
        near->fade = (uint8_t)(255 - alpha);
        near->placement.scale[0] = pass == 0 ? ONE : 2 * ONE;
        near->placement.scale[1] = pass == 0 ? ONE : ONE / 2;
        sr_3d_world_draw(world, pixmaps[0], z_buffer);
        sr_3d_lighting_t lighting;
        sr_3d_world_lighting(world, near->world.t, ONE, SR_3D_NODE_SCOPE_ALL, &lighting);
        sr_3d_transform_t origin;
        sr_3d_transform_identity(&origin);
        sr_3d_clear(pixmaps[1], z_buffer, 0);
        sr_3d_draw_mesh(pixmaps[1], z_buffer, &world->drawn_camera, &lighting, &cube_mesh, NULL, &origin);
        const sr_3d_particles_t* far = sr_3d_world_node_particles(world, pops[1]);
        sr_3d_draw_sprites(pixmaps[1], z_buffer, &world->drawn_camera, far->sprites, far->count);
        const sr_3d_particles_t* drawn = sr_3d_world_node_particles(world, pops[0]);
        for (uint32_t i = 0; i < drawn->count; ++i)
        {
            sr_3d_sprite_instance_t sprite = drawn->sprites[i];
            expect(sprite.scale[0] == ONE, "a particle whose own scale isn't 1");
            for (uint32_t k = 0; k < 2; ++k) { sprite.scale[k] = near->placement.scale[k]; }
            sprite.fade = (uint8_t)(255 - ((255u - sprite.fade) * alpha + 127) / 255);
            sr_3d_draw_sprites(pixmaps[1], z_buffer, &world->drawn_camera, &sprite, 1);
        }
        uint32_t differ = 0;
        uint32_t shown = 0;
        for (int32_t y = 0; y < HEIGHT; ++y)
        {
            const sr_pixel_t* rows[2] = { (const sr_pixel_t*)sr_backbuffer_row(pixmaps[0], y), (const sr_pixel_t*)sr_backbuffer_row(pixmaps[1], y) };
            for (int32_t x = 0; x < WIDTH; ++x)
            {
                differ += rows[0][x] != rows[1][x] ? 1 : 0;
                shown += rows[0][x] != 0 ? 1 : 0;
            }
        }
        expect(differ == 0 && shown > 50, pass == 0 ? "particles drawn otherwise than by hand" : "faded and scaled particles drawn otherwise than by hand");
    }
    expect(sr_3d_world_pick(world, SR_3D_NODE_SCOPE_ALL, 0, 0, NULL) == SR_3D_WORLD_NODE_NONE, "a particle picked");
    sr_3d_z_buffer_destroy(z_buffer);
    for (uint32_t i = 0; i < 2; ++i) { sr_backbuffer_destroy(pixmaps[i]); }
    sr_3d_world_destroy(world);
    expect(live_blocks == 0, "a destroyed world left particles allocated");
}
#undef ONE

bool check_scene(void)
{
    check_create();
    for (uint32_t seed = 1; seed <= 4; ++seed) { check_random_runs(seed); }
    check_limits();
    check_tree();
    check_tree_failures();
    check_transforms();
    check_in_place();
    check_draw();
    check_lighting();
    check_defaults();
    for (uint32_t seed = 1; seed <= 4; ++seed) { check_random_tree(seed); }
    for (uint32_t seed = 1; seed <= 4; ++seed) { check_order(seed); }
    check_order_shown();
    for (uint32_t seed = 1; seed <= 4; ++seed) { check_picking(seed); }
    check_picking_changes();
    check_animation();
    check_held_in_blend();
    check_sprite_sizes();
    for (uint32_t seed = 1; seed <= 4; ++seed) { check_posed_skins(seed, seed > 2); }
    for (uint32_t seed = 1; seed <= 4; ++seed) { check_shared_animator(seed, seed > 2); }
    check_mesh_clips();
    check_animator_failures();
    check_materials();
    check_stepped();
    check_held();
    check_particle_nodes();
    return !failed;
}
