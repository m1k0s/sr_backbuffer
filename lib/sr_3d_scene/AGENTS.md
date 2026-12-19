# lib/sr_3d_scene

The design, and the steps it is built in, are in `TODO_scene.md`. What a change can break:

- Names say what is live: `sr_3d_world_*` is, and the rest is read-only: a whole asset is a plain
  noun (`sr_3d_prefab_t`, `sr_3d_scene_t`), a part of a prefab `sr_3d_prefab_*`, and what any node
  can hold, a prefab's or one added to a world, `sr_3d_node_*`. Constants follow what they describe.
- It includes `sr_3d.h` alone, which stays unaware of nodes.
- Nodes never move: the caller keeps `sr_3d_world_node()`'s pointers. Growing adds blocks, and
  copies only the table of them.
- An instance's nodes are one run of consecutive indices. A node that ends (`sr_3d_world_end_node`)
  keeps its place until its run's last one does, so `run_count` and `run_live`, in the run's first
  place, outlive the node there.
- Free runs are a list threaded through the nodes themselves, in index order, and never touch:
  freeing allocates nothing and can't fail.
- A generation is never 0, so neither `SR_3D_WORLD_HANDLE_NONE` nor a prefab's index passed as a
  handle names a node.
- What allocates is all or nothing: a failure leaves the world as it was.
- `tools/check/check_scene.c` builds an implementation of its own to reach the static functions: a
  new public function is renamed at its top, or the check driver links it twice.
