# lib/sr_3d_scene

What a change can break:

- Names say what is live: `sr_3d_world_*` is, `sr_3d_world_node_*` what acts on one node, and the
  rest is read-only: `sr_3d_scene_t`, `sr_3d_prefab_*` for a whole prefab and what spans its nodes,
  and `sr_3d_node_*` for one stored node (`sr_3d_node_t`) and what concerns one. Constants follow
  what they describe.
- `sr_3d_node_t`, `sr_3d_node_camera_t` and `sr_3d_node_light_t` have no pointers: asset packs hold
  them as they are, so changing one is a new pack version (`lib/sr_assets/AGENTS.md`).
- A stored field of 0 is its default, so a new one needs a 0 that asks for nothing, or a flag where
  0 is a real index. Node 0 is the instance's group, all 0. `sr_3d_world_make_instance` resolves
  the defaults into the live node; cameras and lights stay in place, so read their scope through
  `sr_3d_node_scope`. A live scope of 0, and a pick's, is none.
- It includes `sr_3d.h` alone, which stays unaware of nodes.
- Nodes never move: the caller keeps `sr_3d_world_node()`'s pointers. Growing adds blocks, and
  copies only the table of them.
- An instance's nodes are one run of consecutive indices. A node that ends (`sr_3d_world_end_node`)
  keeps its place until its run's last one does, so `run_count` and `run_live`, in the run's first
  place, outlive the node there.
- Free runs are a list threaded through the nodes themselves, in index order, and never touch:
  freeing allocates nothing and can't fail.
- A generation is never 0, so neither `SR_3D_WORLD_NODE_NONE` nor a prefab's index passed as a
  handle names a node.
- `drawn_alpha` is 0 between draws: the placing pass skips subtrees neither visible nor pickable,
  so what it last set there would be drawn.
- A draw keeps a node's `world` while its placement equals `placed_from` and its parent hasn't
  `moved`. What else can change a transform, as linking a node or skipping it does, must set
  `placed_from.scale[0]` to 0.
- A draw's cost is mostly cache misses: `sr_3d_world_node_t`'s fields are in the order that a draw
  reads them, so time a change to them (`-DPERF_ONLY=graph`).
- Lights are a list in index order, threaded through `next_drawn`, which only what is drawn uses
  otherwise.
- Each mesh's lights are chosen from scratch, keeping nothing between draws, so what ranks a light
  must change smoothly as it or the mesh moves, and a light must reach black where it is swapped
  out: anything that steps (a cone's edge, a clamp that makes lights tie) shows as a flicker.
- Picking goes by `pickable` alone, never `visible` or `fade`: a hidden simple mesh can stand in for
  a detailed one. So a draw places hidden nodes too.
- `sr_3d_world_pick()` reads the last draw's camera and transforms, which a node it skipped doesn't
  have: `placed` tells. A pick skips whole subtrees, as `placed` is out of date under such a node.
- The order to draw in is made anew each draw, from links in the nodes, so it keeps nothing between
  draws and allocates nothing. No two nodes compare equal (`sr_3d_world_drawn_before`), so where
  the sort starts from never shows.
- What is opaque is sorted by depth only where the z-buffer settles what shows: `drawn_unsorted`
  marks the rest, and is set anew for each of a node's parts, as they differ.
- A node has one link but can be drawn in several parts: each must come after the last
  (`sr_3d_world_order_t`).
- Animations on one node have a `sr_3d_world_animator_t` each, linked from the node, but only the
  first's time counts: the others (`group` is `SR_3D_WORLD_NO_RUN`) keep their clips,
  `blend_frame` and `stepped_frame`, and take the rest from it. Each advancing alone would part them, as
  `SR_3D_PLAY_SYNCED` goes by key frames. Keep the struct small: it is read for every animator.
- An animator is freed as its node ends, so its instance's run, whose places its channels and
  posed skins (`next_posed_skin`) index, always outlives it. Either can be a removed node's place:
  `run` tells.
- A skin that an animator poses holds a key frame of its own in a blend (`held_frame`), which only
  `sr_3d_world_node_play()` sets.
- A light or camera node's own copy is what its `object` points to, so readers need nothing more;
  compare `object` with a prefab's table only for nodes that can't have one.
- A node's own copies of materials are a list from its `first_copy`, freed as the node ends.
  What draws or orders a mesh node must read them through `sr_3d_world_own_materials()`, not the
  mesh's submeshes alone: a copy can differ in layer and in whether it blends. Picking reads the
  mesh's own.
- A particle node's `object` is its live `sr_3d_particles_t`, not the prefab's `sr_3d_node_particles_t`,
  which it is only from `sr_3d_world_init_node()` until `sr_3d_world_settle_particles()`. A system
  outlives its node, for the next that fits: reset there whatever a node can leave in it.
- What allocates is all or nothing: a failure leaves the world as it was.
- `tools/check/check_scene.c` builds an implementation of its own to reach the static functions: a
  new public function is renamed at its top, or the check driver links it twice.
