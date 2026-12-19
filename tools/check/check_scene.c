// Part of the check driver (check.c): sr_3d_scene.h's storage of nodes, its tree, its nodes'
// world transforms, and the camera and light a world is drawn with, against plain models.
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
#define sr_3d_world_node_reparent check_scene_world_node_reparent
#define sr_3d_world_instance_node check_scene_world_instance_node
#define sr_3d_world_node_find check_scene_world_node_find
#define sr_3d_world_node_next check_scene_world_node_next
#define sr_3d_world_node_transform check_scene_world_node_transform
#define sr_3d_world_draw_with_args check_scene_world_draw_with_args
#define sr_3d_prefab_node_find check_scene_prefab_node_find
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
    static const sr_3d_scene_t scene = { .fog = &fog, .camera = SR_3D_PREFAB_NONE, .clear = SR_3D_SCENE_CLEAR_COLOR, .background_color = { 4, 5, 6 } };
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
        && root->visible && root->alpha == 255 && root->placement.scale[2] == SR_FIXED_1, "a root other than a group at the identity");
    sr_3d_world_destroy(world);
    sr_3d_world_destroy(NULL);
    expect(live_blocks == 0, "a destroyed world left memory allocated");
}

// The tree. The prefabs' nodes have a letter each as their ids, and so a walk is a string to
// compare: the letters in its order, '.' for an id of 0, which a new group's is.

#define CHECK_NODE(id_, parent_, bone_, kind_, object_, flags_) \
    { .placement = { { (id_) * SR_FIXED_1, 0, 0 }, { 0, 0, 0, SR_3D_QUATERNION_ONE }, { SR_FIXED_1, SR_FIXED_1, 2 * SR_FIXED_1 } }, \
        .object = (object_), .id = (id_), .scope = 6, .parent = (parent_), .frame = 3, .animation = SR_3D_PREFAB_NONE, .bone = (bone_), .kind = (kind_), .flags = (flags_), .alpha = 99 }
#define CHECK_GROUP(id_, parent_, flags_) CHECK_NODE(id_, parent_, SR_3D_NODE_NO_BONE, SR_3D_NODE_KIND_GROUP, NULL, flags_)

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
    CHECK_GROUP('a', SR_3D_PREFAB_NONE, 0),
    CHECK_GROUP('s', 0, 0),
    CHECK_NODE('c', 0, SR_3D_NODE_NO_BONE, SR_3D_NODE_KIND_CAMERA, &tree_camera, 0),
    CHECK_GROUP('h', SR_3D_PREFAB_NONE, SR_3D_NODE_HIDDEN),
    CHECK_GROUP('s', 3, 0),
    CHECK_GROUP('s', SR_3D_PREFAB_NONE, 0),
};
static const sr_3d_prefab_t level = { .nodes = level_nodes, .nodes_count = 6 };
static const sr_3d_scene_t level_scene = { .environment = &level, .camera = 2 };

// A goblin: b(w) t, its w a slot on its second bone.
static const sr_3d_node_t goblin_nodes[] =
{
    CHECK_NODE('b', SR_3D_PREFAB_NONE, SR_3D_NODE_NO_BONE, SR_3D_NODE_KIND_MESH, &tree_mesh, 0),
    CHECK_NODE('w', 0, 1, SR_3D_NODE_KIND_GROUP, NULL, 0),
    CHECK_GROUP('t', SR_3D_PREFAB_NONE, SR_3D_NODE_UNPICKABLE),
};
static const sr_3d_prefab_t goblin_prefab = { .nodes = goblin_nodes, .nodes_count = 3 };
static const sr_3d_node_t sword_nodes[] = { CHECK_GROUP('k', SR_3D_PREFAB_NONE, 0) };
static const sr_3d_prefab_t sword_prefab = { .nodes = sword_nodes, .nodes_count = 1 };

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
    expect(world->camera != SR_3D_WORLD_NODE_NONE && world->camera == sr_3d_world_instance_node(world, root, 2), "a world's camera other than its scene's");

    // Each walk: every node, those not hidden, a subtree's alone, a node's children, up to the
    // root, and the nodes of one id.
    expect_walk(world, root, true, ".aschss", "a walk of every node");
    expect_walk(world, root, false, ".ascs", "a walk past a hidden subtree");
    expect_walk(world, sr_3d_world_instance_node(world, root, 0), true, "asc", "a walk that leaves its subtree");
    expect_walk(world, sr_3d_world_instance_node(world, root, 4), true, "s", "a walk of a node with no children");
    char letters[16] = { 0 };
    uint32_t count = 0;
    for (sr_3d_world_node_handle_t n = sr_3d_world_node(world, root)->first_child; n != SR_3D_WORLD_NODE_NONE && count < 15; n = sr_3d_world_node(world, n)->next_sibling) { letters[count++] = letter(world, n); }
    expect(strcmp(letters, "ahs") == 0, "the root's children");
    memset(letters, 0, sizeof(letters));
    count = 0;
    for (sr_3d_world_node_handle_t n = sr_3d_world_instance_node(world, root, 4); n != SR_3D_WORLD_NODE_NONE && count < 15; n = sr_3d_world_node(world, n)->parent) { letters[count++] = letter(world, n); }
    expect(strcmp(letters, "sh.") == 0, "a node's parents");
    count = 0;
    for (sr_3d_world_node_handle_t n = root; n != SR_3D_WORLD_NODE_NONE; n = sr_3d_world_node_next(world, root, n, false))
    {
        if (sr_3d_world_node(world, n)->id == 's') { ++count; }
    }
    expect(count == 3, "the nodes of one id");

    // Two instances, the last first under their parent, and one inside another.
    const uint32_t slot = sr_3d_prefab_node_find(&goblin_prefab, 'w');
    expect(slot == 1 && sr_3d_prefab_node_find(&level, 's') == 1, "a prefab's node found by its id");
    expect(sr_3d_prefab_node_find(&goblin_prefab, 'x') == SR_3D_PREFAB_NONE && sr_3d_prefab_node_find(&goblin_prefab, 0) == SR_3D_PREFAB_NONE, "an id no node has found");
    const sr_3d_world_node_handle_t spawn = sr_3d_world_node_find(world, root, 's');
    expect(spawn == sr_3d_world_instance_node(world, root, 1), "other than the first node of an id");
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
    expect(sr_3d_world_node_find(world, one, 0) == SR_3D_WORLD_NODE_NONE && sr_3d_world_instance_node(world, one, SR_3D_PREFAB_NONE) == SR_3D_WORLD_NODE_NONE, "nothing looked for, and found");

    // What a node takes from its prefab, and what an added one starts with.
    const sr_3d_world_node_t* node = sr_3d_world_node(world, hand);
    expect(memcmp(&node->placement, &goblin_nodes[1].placement, sizeof(node->placement)) == 0 && node->scope == 6 && node->frame == 3 && node->alpha == 99
        && node->bone == 1 && node->visible && node->pickable && node->kind == SR_3D_NODE_KIND_GROUP, "a node other than its prefab's");
    expect(!sr_3d_world_node(world, sr_3d_world_node_find(world, one, 't'))->pickable && sr_3d_world_node(world, node->parent)->object == &tree_mesh, "a node other than its prefab's");
    const sr_3d_world_node_handle_t added = sr_3d_world_node_add(world, SR_3D_NODE_KIND_SPRITE, &tree_sprite, hand);
    node = sr_3d_world_node(world, added);
    expect(node != NULL && node->object == &tree_sprite && node->kind == SR_3D_NODE_KIND_SPRITE && node->parent == hand && node->next_sibling == sword && node->id == 0 && node->bone == SR_3D_NODE_NO_BONE
        && node->visible && node->pickable && node->alpha == 255 && node->scope == SR_3D_NODE_SCOPE_ALL && node->placement.scale[1] == SR_FIXED_1, "an added node");

    // What is reparented first outlives the instance it was in: another instance, or a node of it.
    sr_3d_world_node(world, sword)->placement.position[1] = 7;
    sr_3d_world_node_reparent(world, sword, root, SR_3D_NODE_NO_BONE);
    expect(sr_3d_world_node(world, sword)->placement.position[1] == 7, "a reparented node's placement changed");
    sr_3d_world_node_remove(world, one);
    expect_walk(world, root, true, ".Skas2bwtchss", "an instance removed, less what was reparented");
    expect(sr_3d_world_node(world, one) == NULL && sr_3d_world_node(world, hand) == NULL && sr_3d_world_node(world, added) == NULL, "a removed subtree's handles give nodes");
    sr_3d_world_node_remove(world, sr_3d_world_node_find(world, two, 't'));
    expect(sr_3d_world_instance_node(world, two, 2) == SR_3D_WORLD_NODE_NONE && sr_3d_world_node_find(world, two, 't') == SR_3D_WORLD_NODE_NONE, "a removed node found in its instance");
    sr_3d_world_node_reparent(world, other_hand, sword, SR_3D_NODE_NO_BONE);
    expect(sr_3d_world_instance_node(world, two, slot) == other_hand && sr_3d_world_node(world, other_hand)->bone == SR_3D_NODE_NO_BONE, "a reparented node isn't its instance's");
    const sr_3d_world_node_handle_t body = sr_3d_world_node_find(world, two, 'b');
    sr_3d_world_node_reparent(world, other_hand, body, 0);
    expect(sr_3d_world_node(world, other_hand)->bone == 0 && sr_3d_world_node(world, other_hand)->parent == body, "a node reparented onto a bone");
    sr_3d_world_node_reparent(world, other_hand, sword, SR_3D_NODE_NO_BONE);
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
    static sr_3d_node_t many_nodes[3 * SR_3D_WORLD_CHUNK_NODES];
    const sr_3d_prefab_t many = { .nodes = many_nodes, .nodes_count = 3 * SR_3D_WORLD_CHUNK_NODES };
    for (uint32_t i = 0; i < many.nodes_count; ++i)
    {
        many_nodes[i] = goblin_nodes[2];
        if (i > 0) { many_nodes[i].parent = (uint16_t)(i - 1); }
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
    sr_3d_world_place_nodes(world, SR_3D_NODE_SCOPE_ALL);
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

    // The pass leaves a hidden subtree as it was. Asked for, its nodes' are as they are now.
    sr_3d_world_node(world, outer)->visible = false;
    sr_3d_world_node(world, root)->placement.position[2] = 0;
    sr_3d_world_node(world, inner)->placement.position[0] = 0;
    const sr_3d_transform_t before = sr_3d_world_node(world, inner)->world;
    sr_3d_world_place_nodes(world, SR_3D_NODE_SCOPE_ALL);
    expect(memcmp(&before, &sr_3d_world_node(world, inner)->world, sizeof(before)) == 0 && sr_3d_world_node(world, root)->world.t[2] == 0, "the pass went into a hidden subtree");
    sr_3d_transform_t hidden;
    sr_3d_world_node_transform(world, inner, &hidden);
    expect(hidden.t[2] == 0 && hidden.t[0] == before.t[0] && hidden.t[1] == 0, "a hidden node's transform");

    // A sword in a hand, on a bone of a body whose scale isn't uniform, in each of two poses, then
    // with the hand off the bone.
    const sr_3d_world_node_handle_t goblin = sr_3d_world_instantiate(world, &goblin_prefab, root);
    const sr_3d_world_node_handle_t body = sr_3d_world_instance_node(world, goblin, 0);
    const sr_3d_world_node_handle_t hand = sr_3d_world_instance_node(world, goblin, 1);
    const sr_3d_world_node_handle_t sword = sr_3d_world_node_add(world, SR_3D_NODE_KIND_GROUP, NULL, hand);
    place(world, body, (const float[3]) { 5, 0, 0 }, 0, (const float[3]) { 1, 2, 1 });
    place(world, hand, (const float[3]) { 0, 2, 2 }, 0, ones);
    place(world, sword, (const float[3]) { 1, 0, 0 }, 0, ones);
    static const float at_rest[3][4] = { { 1, 0, 0, 6 }, { 0, 2, 0, 4 }, { 0, 0, 1, 2 } };
    expect_transform(world, sword, at_rest, "a transform on a bone at rest");
    sr_3d_world_node(world, body)->pose.frame = 1;
    sr_3d_world_node(world, body)->pose.next_frame = 1;
    expect_transform(world, sword, (const float[3][4]) { { 0.5f, 0, 0, 6.5f }, { 0, 0, -1, -2 }, { 0, 0.5f, 0, 1 } }, "a transform on a posed bone");
    sr_3d_world_node_reparent(world, hand, body, SR_3D_NODE_NO_BONE);
    expect_transform(world, sword, at_rest, "a transform off its bone");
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

// The camera and light a world is drawn with, with nothing in it to draw: the pixels are for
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
    expect(world->drawn_light.color.r == 0 && world->drawn_light.color.g == 0 && world->drawn_light.color.b == 0, "a light with none in the world");
    const sr_pixel_t* pixels = (const sr_pixel_t*)pixmap->buffer;
    expect(pixels[0] == SR_PIXEL_BLACK, "a clear not asked for");

    // Lights in the order of their indices: one of another scope, one that isn't directional and
    // the one. Hidden, there is none, though the camera is hidden too and still drawn through.
    sr_3d_world_node_handle_t added[3];
    for (uint32_t i = 0; i < 3; ++i) { added[i] = sr_3d_world_node_add(world, SR_3D_NODE_KIND_LIGHT, &lights[i], outer); }
    world->clear = SR_3D_SCENE_CLEAR_COLOR;
    world->background_color[0] = 255;
    sr_3d_world_draw(world, pixmap, NULL);
    expect(world->drawn_light.color.r == 0 && world->drawn_light.color.b == SR_FIXED_1, "the light of the camera's scope");
    expect(memcmp(&world->drawn_light.transform, &sr_3d_world_node(world, added[2])->world, sizeof(sr_3d_transform_t)) == 0, "where the light is");
    expect(pixels[0] == SR_PIXEL_RED && pixels[31] == SR_PIXEL_RED, "the colour cleared to");
    sr_3d_world_node(world, outer)->visible = false;
    sr_3d_world_node(world, camera)->placement.position[2] = 2 * SR_FIXED_1;
    sr_3d_world_draw(world, pixmap, NULL);
    expect(world->drawn_light.color.b == 0, "a hidden light lights");
    expect_near(world->drawn_camera.transform.t, (const float[3]) { 2, -2, 8 }, 3, "where a hidden camera is");

    // A camera of the caller's own draws every scope, so the first light is the first directional.
    sr_3d_world_node(world, outer)->visible = true;
    sr_3d_camera_t own = world->drawn_camera;
    place(world, outer, (const float[3]) { 0, 0, 0 }, 0, ones);
    own.transform.t[0] = 77;
    sr_3d_world_draw(world, pixmap, NULL, .camera = &own);
    expect(world->drawn_camera.transform.t[0] == 77 && world->drawn_light.color.r == SR_FIXED_1, "the caller's camera");
    sr_3d_world_destroy(world);
    sr_backbuffer_destroy(pixmap);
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

// Places a node at random. No scale is over 1, so that a deep tree's transforms stay in range.
static void place_at_random(const sr_3d_world_t* world, sr_3d_world_node_handle_t handle)
{
    sr_3d_world_node_t* node = sr_3d_world_node(world, handle);
    sr_fixed_t axis[3];
    for (uint32_t i = 0; i < 3; ++i)
    {
        node->placement.position[i] = (sr_fixed_t)random_below(8 * SR_FIXED_1) - 4 * SR_FIXED_1;
        node->placement.scale[i] = (sr_fixed_t)(SR_FIXED_1 / 2 + random_below(SR_FIXED_1 / 2)) * (random_below(8) == 0 ? -1 : 1);
        axis[i] = (sr_fixed_t)random_below(2 * SR_FIXED_1) - SR_FIXED_1;
    }
    axis[0] += axis[0] == 0;
    sr_3d_quaternion_rotation(&node->placement.rotation, (sr_fixed_t)random_below(360 * SR_FIXED_1), axis[0], axis[1], axis[2]);
    node->pose.frame = (uint16_t)random_below(2);
    node->pose.next_frame = (uint16_t)random_below(2);
    node->pose.blend = (sr_fixed_t)random_below(SR_FIXED_1 + 1);
}

// Every node's transform, by the pass and by sr_3d_world_node_transform(), against its line of
// transforms multiplied along the list.
static void compare_transforms(sr_3d_world_t* world)
{
    static sr_3d_transform_t line[512];     // The transform at each depth above where the list is.
    sr_3d_world_place_nodes(world, SR_3D_NODE_SCOPE_ALL);
    for (uint32_t i = 0; i < tree_count && !failed; ++i)
    {
        const sr_3d_world_node_t* node = sr_3d_world_node(world, tree[i].handle);
        const uint32_t depth = tree[i].depth;
        sr_3d_transform_t local;
        sr_3d_transform_from_placement(&local, &node->placement);
        if (depth == 0)
        {
            line[0] = local;
        }
        else
        {
            line[depth] = line[depth - 1];
            if (node->bone != SR_3D_NODE_NO_BONE)
            {
                sr_3d_transform_t bone;
                sr_3d_skin_bone_transform(&tree_mesh, &sr_3d_world_node(world, node->parent)->pose, node->bone, &bone);
                sr_3d_transform_multiply(&line[depth], &line[depth], &bone);
            }
            sr_3d_transform_multiply(&line[depth], &line[depth], &local);
        }
        sr_3d_transform_t transform;
        sr_3d_world_node_transform(world, tree[i].handle, &transform);
        expect(memcmp(&node->world, &line[depth], sizeof(transform)) == 0, "the pass's transform other than its line's multiplied");
        expect(memcmp(&transform, &line[depth], sizeof(transform)) == 0, "a node's transform other than its line's multiplied");
    }
}

// Instances and nodes made, moved and removed in a random order, every walk against the list, and
// now and then every transform.
static void check_random_tree(uint32_t seed)
{
    static walked_t moved[512];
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
            const walked_t made[4] = { { instance, depth }, { sr_3d_world_instance_node(world, instance, 0), depth + 1 },
                { sr_3d_world_instance_node(world, instance, 1), depth + 2 }, { sr_3d_world_instance_node(world, instance, 2), depth + 1 } };
            tree_insert(i + 1, made, 4);
            for (uint32_t k = 0; k < 4; ++k) { place_at_random(world, made[k].handle); }
        }
        else if (op < 5 && tree_count < 512)
        {
            const walked_t made = { sr_3d_world_node_add(world, SR_3D_NODE_KIND_GROUP, NULL, tree[i].handle), depth };
            tree_insert(i + 1, &made, 1);
            place_at_random(world, made.handle);
        }
        else if (op < 8 && i != 0)
        {
            const uint32_t count = subtree_end(i) - i;
            const uint32_t parent = random_below(tree_count);
            if (parent >= i && parent < i + count) { continue; }
            const bool skinned = sr_3d_world_node(world, tree[parent].handle)->kind == SR_3D_NODE_KIND_MESH;
            sr_3d_world_node_reparent(world, tree[i].handle, tree[parent].handle, skinned ? random_below(2) : SR_3D_NODE_NO_BONE);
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
        if (step % 64 == 0 && !failed) { compare_transforms(world); }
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

bool check_scene(void)
{
    check_create();
    for (uint32_t seed = 1; seed <= 4; ++seed) { check_random_runs(seed); }
    check_limits();
    check_tree();
    check_tree_failures();
    check_transforms();
    check_draw();
    for (uint32_t seed = 1; seed <= 4; ++seed) { check_random_tree(seed); }
    return !failed;
}
