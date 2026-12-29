// sr_3d.h's implementation for the C# bindings, in place of apps/shared's, with what they need of the
// queue in it (sr_3d_draw_mesh_queue), which sr_3d.h keeps to itself: see sr_unity.h.
#define SR_3D_IMPLEMENTATION
#include "sr_3d.h"
#include "sr_unity.h"

sr_backbuffer_t* sr_unity_queued(void)
{
    return sr_3d_draw_mesh_queue.backbuffer;
}

void sr_unity_draw_queued(void)
{
    const sr_backbuffer_t* backbuffer = sr_3d_draw_mesh_queue.backbuffer;
    if (backbuffer != NULL && !sr_backbuffer_is_recording(backbuffer)) { sr_3d_draw_mesh_queued(false); }
}

void sr_unity_queue_failed(sr_backbuffer_t* queued)
{
    sr_3d_draw_mesh_queue_t* queue = &sr_3d_draw_mesh_queue;
    // sr_3d_draw_mesh_run_queue() lets go of the backbuffer before it draws, and of the clears and groups after it.
    const bool drawn = !queue->clear && !queue->clears_depth && queue->first_group == queue->group_count;
    if (queue->backbuffer != NULL || drawn) { return; }
    if (queued != NULL) { sr_3d_draw_mesh_swap_scissor(queued, queue); }
    queue->clear = false;
    queue->clears_depth = false;
    queue->first_group = queue->group_count;
    queue->prepared_groups = queue->group_count;
    queue->holds_list = false;
    sr_3d_draw_mesh_empty();
}

// ---------------------------------------------------------------------------------------
// What C# passes by value

// The fogs that what is queued is drawn in, in blocks that never move, as it points into them.
typedef struct fogs_t
{
    struct fogs_t* next;
    uint32_t count;
    sr_3d_fog_t fogs[32];
} fogs_t;

static fogs_t* kept_fogs;

// A copy of a fog that lasts until what is queued has been drawn, the same one for the same fog, as
// sprites in one fog are drawn together. NULL if there is no memory for it.
static const sr_3d_fog_t* fog_keep(const sr_3d_fog_t* fog)
{
    if (sr_3d_draw_mesh_queue.backbuffer == NULL && !sr_3d_draw_mesh_pending())
    {
        for (fogs_t* block = kept_fogs; block != NULL; block = block->next) { block->count = 0; }
    }
    fogs_t** end = &kept_fogs;
    for (; *end != NULL; end = &(*end)->next)
    {
        fogs_t* block = *end;
        for (uint32_t i = 0; i < block->count; ++i)
        {
            const sr_3d_fog_t* kept = &block->fogs[i];
            if (memcmp(kept->color, fog->color, sizeof(fog->color)) == 0 && kept->near_distance == fog->near_distance && kept->far_distance == fog->far_distance) { return kept; }
        }
        // Blocks are filled in order, so those after it are empty.
        if (block->count < sizeof(block->fogs) / sizeof(block->fogs[0])) { break; }
    }
    if (*end == NULL)
    {
        *end = (fogs_t*)sr_unity_allocator.allocate(sr_unity_allocator.data, sizeof(fogs_t));
        if (*end == NULL) { return NULL; }
        (*end)->next = NULL;
        (*end)->count = 0;
    }
    sr_3d_fog_t* kept = &(*end)->fogs[(*end)->count++];
    *kept = *fog;
    return kept;
}

// Draws what is queued for a backbuffer other than the one about to be drawn into.
static void draw_queued_elsewhere(const sr_backbuffer_t* backbuffer)
{
    if (sr_3d_draw_mesh_queue.backbuffer != backbuffer) { sr_unity_draw_queued(); }
}

void sr_unity_draw_mesh(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_lighting_t* lighting, const sr_3d_mesh_t* mesh, const sr_3d_pose_t* pose, sr_3d_draw_mesh_args_t args)
{
    draw_queued_elsewhere(backbuffer);
    bool kept = true;
    const sr_3d_material_t* materials[SR_3D_MESH_MAX_SUBMESHES];
    if (backbuffer != NULL && backbuffer->display != NULL)
    {
        // The library copies materials given one for each submesh.
        if (args.material != NULL && mesh->submeshes_count <= SR_3D_MESH_MAX_SUBMESHES)
        {
            for (uint32_t i = 0; i < mesh->submeshes_count; ++i) { materials[i] = args.material; }
            args.material = NULL;
            args.materials = materials;
        }
        if (args.fog != NULL)
        {
            const sr_3d_fog_t* fog = fog_keep(args.fog);
            kept = fog != NULL;
            if (kept) { args.fog = fog; }
        }
    }
    sr_3d_draw_mesh_with_args(backbuffer, z_buffer, camera, lighting, mesh, pose, args);
    if (!kept) { sr_unity_draw_queued(); }
}

void sr_unity_draw_sprites(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_sprite_instance_t* sprites, sr_3d_draw_sprites_args_t args)
{
    draw_queued_elsewhere(backbuffer);
    bool kept = true;
    if (backbuffer != NULL && backbuffer->display != NULL && args.fog != NULL)
    {
        const sr_3d_fog_t* fog = fog_keep(args.fog);
        kept = fog != NULL;
        if (kept) { args.fog = fog; }
    }
    sr_3d_draw_sprites_with_args(backbuffer, z_buffer, camera, sprites, args);
    if (!kept) { sr_unity_draw_queued(); }
}

void sr_unity_draw_triangle_list(sr_3d_triangle_list_t* list, sr_3d_draw_triangle_list_args_t args)
{
    draw_queued_elsewhere(args.backbuffer);
    sr_3d_draw_triangle_list_with_args(list, args);
}

void sr_unity_draw_world(sr_3d_world_t* world, sr_backbuffer_t* backbuffer, sr_3d_world_draw_args_t args)
{
    draw_queued_elsewhere(backbuffer);
    sr_3d_world_draw_with_args(world, backbuffer, args);
}
