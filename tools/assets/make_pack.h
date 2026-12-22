// What make_pack.py generates of the headers it is given, for make_pack.c.
#ifndef MAKE_PACK_H_
#define MAKE_PACK_H_
#include "sr_assets.h"

// An asset of the headers': its name, its struct (an sr_3d_mesh_t for a mesh, and so on) and, if its
// header names its clips, their names. Otherwise clip_names is NULL.
typedef struct
{
    sr_assets_type_t type;
    const char* name;
    const void* asset;
    const char* const* clip_names;
    uint32_t clip_names_count;
} make_pack_asset_t;

// The assets, up to one whose name is NULL: every prefab after every mesh, whose clips' names it may
// take, and every scene after every prefab, which names the clips of an environment they share.
extern const make_pack_asset_t make_pack_assets[];
// The headers' <NAME>_NODE_NAMES, up to a NULL.
extern const char* const make_pack_node_names[];

#endif
