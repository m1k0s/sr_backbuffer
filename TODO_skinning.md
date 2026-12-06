# Skinning in place of morph frames

Animated meshes are key frames of whole-mesh positions and normals, blended between two frames
per vertex: Unity skins offline and the exporter bakes the result. It was chosen over skinning for
speed. Two things change that. Lockstep vertices (one index a vertex, which this builds on)
put a frame's every vertex in it, 1.64 times the character's positions, so the character's 47
frames grow from 243 KB to about 386 KB, and all its 32 clips would pass 1.3 MB. And skinning
measures cheaper than feared (below).

So every animated mesh takes a skin, one or two bones a vertex, and morph frames go.

## What the caller writes

Nothing changes for drawing. A pose still picks two key frames and a blend; they are key frames
of the mesh's bones rather than of its vertices. Clips, the animator and instances are as they
are.

```c
sr_3d_animator_pose(&hero, &pose);
sr_3d_draw_mesh(bb, z, &camera, &light, hero_mesh(), &pose, &model);   // as now
```

New: a caller attaching something to a bone (a weapon in a hand) gets that bone's transform for
a pose, and the exporter writes bone names as an enum, as it does clip names.

```c
sr_3d_transform_t hand;
sr_3d_skin_bone_transform(hero_mesh(), &pose, HERO_BONE_HAND_R, &hand);
sr_3d_transform_multiply(&sword_model, &model, &hand);
```

A mesh built as the program runs from rigid parts (alien_march_3d's figures) gives each part a
bone and each vertex its part's bone, and its key frames a transform a part where it had whole
copies of the mesh.

## The library

```c
typedef struct
{
    uint8_t bones[2];                   ///< The bones it follows: the second is ignored with a weight of 0.
    uint8_t weight;                     ///< How much of the second bone, from 0 to 255 for 0 to 1.
} sr_3d_skin_vertex_t;

typedef struct
{
    const sr_3d_skin_vertex_t* vertices;    ///< One a mesh vertex, those on one bone first.
    uint16_t rigid_count;                   ///< How many of them are on one bone.
    const int16_t* frames;                  ///< Each key frame's bone transforms, bones_count each: a rotation (4) and a translation (3).
    uint8_t bones_count;
} sr_3d_skin_t;
```

`sr_3d_mesh_t` gains `const sr_3d_skin_t* skin` (NULL for a mesh that isn't animated) and loses
`frames_count`: positions and normals are the rest pose alone. Clips index the skin's frames.

- A key frame holds each bone's transform from the mesh at rest to the pose, in model space: the
  exporter folds the bind pose and the hierarchy in, so the library walks no skeleton. A rotation
  is a unit quaternion in `int16_t` (14 fraction bits), a translation on the positions' steps,
  and a uniform scale (12 fraction bits), which applies first: 16 bytes a bone a frame. The scale
  goes into the bone's matrix, so it costs nothing a vertex, and normals turn by the rotation
  alone. A scale per axis was turned down: a Unity bone's scale is along the bone's own axes,
  which model space turns, so only a full matrix holds it, and normals would need renormalising
  on every scaled bone.
- Per draw, each bone's two key frames are blended (quaternions as `sr_3d_quaternion_interpolate`
  does, translations straight), made a matrix and multiplied by the modelview: bones_count
  matrices into the scratch, 48 bytes each. Nothing allocated per frame.
- Per vertex: a rigid vertex is transformed by its bone's matrix, positions and normals; a blended
  one by its two bones' matrices blended by weight. Normals then need transforming, where today a
  rigid mesh lights them in model space; they aren't renormalised, as blended morph normals
  aren't now.
- The bounding box must hold every pose: the exporter works it out over every key frame's skinned
  vertices, as it does over morph frames now.

## Cost

Measured on the ESP32 (issue 298's comments; the T-Display-S3-AMOLED and the Waveshare V2 time
the loops alike): over character_male_g's 550 positions, projection left out.

| | us |
|---|---|
| morph loop (positions blended and transformed, normals blended) | 349 |
| 1 bone (positions and normals transformed) | 373 |
| 2 bones (12 matrix entries blended, then as 1 bone) | 791 |

The character draws in 10.8 ms at 536x240. Half its vertices on two bones costs 2.1% of that over
the morph, all of them 4.1%; the lockstep format scales both by its 1.64 times the vertices. The
loops ran on cached data: a playing morph streams new frames from flash, a skin doesn't. The
2-bone loop is untuned: transforming by each bone and blending the results may beat blending the
matrices.

## Size

Bone counts are guesses until the character is re-exported: 20 bones assumed.

| | morph, lockstep | skinned |
|---|---|---|
| character, 5 clips (47 frames) | about 386 KB | about 30 KB: 903 vertices of 12 bytes, 15 KB of bone frames |
| character, all 32 clips (181 frames) | about 1.3 MB | about 73 KB: 58 KB of bone frames |

## The exporter

- A SkinnedMeshRenderer exports a skin: the two largest of Unity's up to four weights,
  renormalised; each sampled frame's bone matrices times the bind poses, as quaternion and
  translation; vertices sorted rigid first.
- Key frame reduction stays: a frame is dropped if blending its neighbours' bones reproduces its
  skinned vertices within the tolerance.
- A mesh with clips but no SkinnedMeshRenderer (child objects that move) exports a skin of a bone
  a moving object, each vertex on its object's bone.
- Unity's four-bone result can differ from two at joints that twist: check the character's clips
  in the animation viewer against Unity.

## Migration

- `character_male_g.h` needs re-exporting from Unity: the skin isn't in the C file. Its pixels
  change: compare with `regression.sh --compare`.
- Content built with morph frames is redone with skins: alien_march_3d's builder (an alien's
  limbs, a shield chunk's rubble, a bone a piece, squashes and flattening made uniform). The
  animation test's column has a skinned twin, `test_3d_skinning` (three bones, bending, twisting
  and growing), which replaces it when morph frames go.
- CHANGELOG lines for the skin and the removed morph frames.

Public changes: `sr_3d_skin_t` (with a `frames_count` of its own), `sr_3d_skin_vertex_t`,
`sr_3d_skin_bone_transform`, `sr_3d_mesh_t::skin`, `SR_3D_SKIN_BONE_SIZE`,
`SR_3D_SKIN_ROTATION_SHIFT`, `SR_3D_SKIN_SCALE_SHIFT`. Removed: `sr_3d_mesh_t::frames_count`.

## Steps

1. The library: `sr_3d_skin_t`, the per-draw bone matrices, the vertex loops (rigid run, blended
   run), `sr_3d_skin_bone_transform`, beside morph frames. The animation test's column gets
   bones to check it.
2. alien_march_3d's figures and shields redone with bones.
3. The exporter writes skins. The user re-exports the character; the animation viewer checks its
   clips. Time it skinned against morphed on the ESP32.
4. Morph frames removed: `frames_count`, the blend loops, their tests.

## Open questions

- Runtime bone control (a head turned towards a target, IK): the frames are model-space, so it
  would need the hierarchy. Not planned.
