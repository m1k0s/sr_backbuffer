# Animation: morph targets baked from Unity

Animated meshes for `sr_3d.h`, PS1 style: key frames of whole-mesh positions and normals,
blended between two frames per vertex. Skinning is too heavy for the ESP32, so Unity does it
offline and exports the result. It serves the character that replaces the test scenes' mannequin
(#301), a viewer app for its clips and a small 3D game example built on it.

## What the caller writes

Before:

```c
sr_3d_draw_mesh(bb, z, &camera, &light, mannequin_mesh(), &model);
instances[n++] = (sr_3d_mesh_instance_t){ mannequin_mesh(), model };
```

After:

```c
const sr_3d_mesh_t* hero = hero_mesh();                         // exported with frames and clips
sr_3d_pose_t pose;
sr_3d_animation_pose(&hero->clips[HERO_CLIP_RUN], time, &pose);  // time in sr_fixed_t seconds
sr_3d_draw_mesh(bb, z, &camera, &light, hero, &pose, &model);   // NULL pose: the first frame
instances[n++] = (sr_3d_mesh_instance_t){ hero, model, pose };  // a zeroed pose: the first frame
```

An unanimated mesh takes a `NULL` pose (or a zeroed one in an instance) and draws as it does now.
Usage is the same for a whole-frame display and a banded one.

## The library

- **`sr_3d_mesh_t`** gains key frames and clips (built: `frames_count`, `clips`,
  `clips_count`). The frames hold positions and normals only: texture coordinates, colours,
  strips and materials stay shared. The frames are one after another in `positions` and
  `normals`, each `positions_count` and `normals_count` entries, so the first frame is where it
  is for an unanimated mesh and every mesh keeps working. The bounding box (`positions_extents`
  about `positions_center`) holds every frame.
- **Clip** (built: `sr_3d_animation_clip_t`): first frame, frame count, whether it loops, and
  frames per second or, for key frame reduction (option 2), each frame's time (`frame_times`,
  with the duration after them for a looping clip).
  The exporter writes an enum of clip indices beside the mesh (`HERO_CLIP_RUN`).
- **`sr_3d_pose_t`:** two frame indices and a blend between them (see The pose below).
- **`sr_3d_animation_pose(clip, time, pose)`:** wraps or clamps the time to the clip, then picks
  the two frames and the blend. Pure arithmetic; it touches no mesh data.
- **Drawing:** `sr_3d_draw_mesh` and `sr_3d_prepare_mesh` take a `const sr_3d_pose_t*` after the
  mesh; `sr_3d_mesh_instance_t` gains a `pose` member. The geometry stage blends each position as
  it reads it, before the model transform, and each normal before lighting it. Blended normals
  stay in 8 bits and are lit as stored, the light scaled once per mesh as it is now. They aren't
  renormalised: neighbouring frames are close enough for diffuse lighting (measure against
  renormalising with `sr_maths_reciprocal_sqrt` before deciding).
- **Storage:** each frame in the mesh's own format: `int16_t` positions on the mesh's
  `positions_range_log2` about its `positions_center`, which then hold every frame, and `int8_t`
  normals. Positions and normals keep
  their own indices, so texture and normal seams add nothing to a frame. Read in place from flash
  (see Size below).
- **Allocation:** none per frame. The blend feeds the transform that already reads each position.
- **Cost:** a few multiplies per vertex on top of the transform. Measure `test_3d` and
  `test_3d_scene` on the ESP32 with `SR_3D_PROFILE`, an unanimated mesh before and after (it
  should not move) and the animated character.

Public additions: `sr_3d_pose_t`, the clip struct, `sr_3d_animation_pose`, the new mesh fields,
the pose parameter and member. The change in signature touches about 25 callers in `apps/` and
`tools/check/`, which pass `NULL`. Every addition needs its Doxygen and a CHANGELOG line.

## Size

Morph targets grow with vertices times frames, so this is the design's main risk. The PS1 had
2 MB of RAM for everything and its vertex-animated characters needed heavy compression. Our
boards are roomier: every ESP32 env has 16 MB of flash (`default_16MB.csv`: two 6.25 MB app
partitions for OTA, 3.4 MB of SPIFFS) and 8 MB of PSRAM, and the demo's firmware is 610 KB. The
frames are `const` and read in place from flash through the cache, and must never be copied into
internal RAM, which the frame buffer fills.

Bytes per vertex per frame, and what a 600-vertex character takes. The vertex count is a guess
until the model is downloaded: count it first.

| Format | Bytes | 8 clips, 120 frames | 32 clips, 720 frames |
|---|---|---|---|
| `sr_fixed_t` positions and normals, as meshes are now | 24 | 1.7 MB | 10.4 MB, doesn't fit |
| `int16_t` positions, `int8_t` normals | 9 | 650 KB | 3.9 MB |
| Positions packed 11-11-10 in 32 bits, `int8_t` normals | 7 | 500 KB | 3.0 MB |
| Rigid parts: 20 bone transforms a frame, 14 bytes each | 280 a frame | 34 KB | 200 KB |

(120 frames is about 8 one-second clips at 15 frames per second; 720 is all 32 of Mini
Characters' clips at 1.5 s average.)

One character with a chosen set of clips fits at 9 or 7 bytes with nothing more. All clips, or
several characters, need the options below. Cost besides flash: an upload of a few MB takes tens
of seconds on every iteration.

Measured on the export of `character_male_g`: 550 positions and 481 normals a frame, 181 key
frames for all 32 clips (they last 0.1 to 1.3 s), 850 KB. Key frame reduction kept 181 of 205
sampled frames. Everything fits without the options below.

### Options

1. **Fewer frames:** export only the clips an app uses, at 10 to 15 frames per second; the blend
   fills between. Exporter only.
2. **Key frame reduction:** the exporter drops each frame that blending its neighbours reproduces
   within a tolerance (idles and holds drop most). Clips then carry each kept frame's time, and
   `sr_3d_animation_pose()` searches them; the pose and the blend stay as they are. Likely 2 to 4
   times smaller on real clips: measure.
3. **Tighter packing than the mesh format's 9 bytes:** frame positions as 11-11-10 bits in 32
   bits (about 1/1000 of the character's size, well under a pixel at our sizes), normals as
   `int8_t`. Unpacking is a few shifts a vertex, and frames then differ from the mesh's own
   format. Octahedral normals in 2 bytes save one more but need a reciprocal square root per
   normal to decode: not worth it.
4. **Only the vertices that move:** per clip, a list of the vertices that move beyond a tolerance,
   the rest taken from the first frame. An idle moves few. The indirection costs a lookup a vertex.
5. **Deltas from the first frame in 8 bits,** with a scale per clip: 3 bytes for a position and
   random access kept. Precision is the risk: an arm swings across most of the character, so 8
   bits give about a pixel of error on a 240-row screen. Deltas from the previous frame are
   smaller but lose random access, which scrubbing and blending between clips need.
6. **Compressed in flash, decoded into PSRAM** when a clip starts: any scheme then, deltas and
   entropy coding included, with random access after decoding. It costs a hitch when a clip
   starts, and both clips decoded during a blend between them. The buffer grows and keeps its
   memory, as the library requires. Most code, so last.
7. **Rigid parts:** most low-poly character vertices follow one bone. Store each bone's transform
   per frame (a quaternion and a translation in `int16_t`), give each vertex its bone, and morph
   only the vertices weighted to several bones, at the joints. 15 to 50 times smaller, and a
   transform per part costs little. It changes the design (bones, not frames, for most vertices)
   and the exporter (split by bone weight), so it is the fallback if 1 to 4 aren't enough. A
   character modelled as rigid blocks needs no morphing at all.
8. **Frames in a data partition:** the frames in their own flash partition, mapped
   (`esp_partition_mmap`) and flashed once, so the app's uploads stay small. Platform code, behind
   `platform.h`; the library still takes a pointer. Helps the upload time, not the size.

### Recommendation

Start with the mesh format (9 bytes) and 1, and build 2 in the exporter from the start, as it
changes only what the exporter writes and the clip's key times. That should fit one character
with all its clips in 1 to 2 MB. Add 3 if that is short. Measure the real model before deciding
on 4 or 7; 6 only if those fall short.
Repartition (one app partition without OTA, about 15 MB) before reaching for any of them if only
the room is short.

## The pose

```c
/**
 *  Where an animated mesh is in its animation: a blend between two of its key frames.
 *  sr_3d_animation_pose() works one out from a clip and a time. A zeroed pose is the first
 *  frame, and an unanimated mesh ignores its pose.
 */
typedef struct
{
    uint16_t frame;         ///< The key frame to blend from, an index into the mesh's frames.
    uint16_t next_frame;    ///< The key frame to blend to.
    sr_fixed_t blend;       ///< How far from frame to next_frame, from 0 to SR_FIXED_1.
} sr_3d_pose_t;
```

- Frame indices, not a clip and a time: the vertex blend needs only the two frames and a weight,
  so clips never reach the geometry stage.
- Two independent frames, not `frame` and `frame + 1`: a looping clip blends its last frame into
  its first, and a game can blend between clips (below).
- `uint16_t` indices because instances store the pose; 8 bytes in all. Read as 32-bit values.
- An index past the mesh's frames fails an `assert`, as vertex indices do.
- Blending `int16_t` positions needs about 8 bits of weight, so the geometry stage may take
  `blend >> (SR_FIXED_SHIFT - 8)` and multiply in 32 bits. The field stays `sr_fixed_t`.

### Blending from one clip into another

Every clip's frames are in the mesh's one list of frames, so `frame` and `next_frame` can come
from different clips. Switching from walk to run straight away snaps the character into another
shape. A game blends across instead, over a short transition (about 0.2 s):

1. **Start:** take walk's pose at that moment and hold its nearer frame. Aim at the run frame at
   the same point of its cycle, so the feet carry on where they were rather than jumping:
   `run_frame = run->first_frame + (held - walk->first_frame) * run->frame_count / walk->frame_count`.
2. **During:** fill in the pose itself, ramping the blend from 0 to `SR_FIXED_1`.
3. **End:** play run with `sr_3d_animation_pose()`, its time starting at `run_frame`'s, so the
   cycle carries on from the frame the transition reached.

```c
// Each frame of the transition.
sr_fixed_t t = SR_FIXED_DIV(time - transition_start, TRANSITION_TIME);
pose.frame = (uint16_t)held;
pose.next_frame = (uint16_t)run_frame;
pose.blend = t < SR_FIXED_1 ? t : SR_FIXED_1;
sr_3d_draw_mesh(bb, z, &camera, &light, hero, &pose, &model);
```

This is a freeze and blend: walk stops on its held frame while the character morphs into run.
At 0.2 s, PS1-style, the eye takes it for a step. A true crossfade, where both clips keep playing
as they mix, blends four frames and needs a second pose and a weight. It isn't in this design:
add it only if the game example shows the freeze.

The game example does this in its own code, as the library needs nothing more. If every game
writes the same lines, it moves into the library as a helper.

## The exporter (`mesh_3d_unity_exporter/MeshExporter.cs`)

Built, and run on `character_male_g` (re-exporting it gives the committed header byte for byte):

- Takes `SkinnedMeshRenderer`s as well as `MeshFilter`s. The clips are those of an Animation
  component or Animator on the selection, in its order (so an app's export holds only the clips
  it plays), or else every clip of a skinned model's FBX, by name.
- Samples each clip at 15 frames per second (`AnimationMode.SampleAnimationClip`, then
  `BakeMesh`), and treats it as looping when Loop Time is set or it ends where it starts. Keeps
  the frames that blending their kept neighbours can't reproduce within 1/256 of the mesh's
  size (normals within 0.02); a clip that drops any carries `frame_times`.
- Merges positions and normals only where they are equal in every frame (`Track`).
- Writes the frames, the clips (a comment each: duration, frames kept of sampled, looping), and
  in the mesh's single header the clip enum (`<NAME>_CLIP_IDLE`, `<NAME>_CLIP_COUNT`) and names
  (`<NAME>_CLIP_NAMES`). It logs each clip and the frames' size.
- A mesh with no clips exports as before.

## The character

Kenney Mini Characters 1 (CC0, 12 characters, 32 animations each), replacing the mannequin
(#301).
Check the licence file in the download and that the clips survive the FBX import (a user reports
an import that dropped them). Pick idle, walk, run and jump to start.

## The viewer app (`apps/animation_viewer/`)

Built, run on macOS; its buttons and touch untried by hand, and not yet on a board.

A one-file example, like `orbit_camera`, separate from the game. It shows the character's clips
and what the library does with them, and doubles as the check of each export: every clip, frame
by frame. It has to be useful with two buttons alone, and gets richer with touch.

Every board has two inputs: each T-Display its two buttons, the AMOLED touch board BOOT and its
circle (sent as `APP_KEY_BUTTON_1 + 1`). The Waveshare has only BOOT, so there touch stands in
for the second button. The desktops map the arrow keys and space as usual.

On screen, in every mode: the character on a floor, the camera turning slowly round it, and a
line of text with the clip's name, the frame and a bar for the blend between frames.

**Two buttons:**

| Input | Does |
|---|---|
| Button 1, tap | The next clip, blending across over 0.2 s (Blending from one clip into another). |
| Button 1, hold | The previous clip, then one more each half second while held. |
| Button 2, tap | The next playback mode: normal; quarter speed; key frames only, no blending. The last shows what the blend adds, at the frame rate the clip was baked at. |
| Button 2, hold | Pause, and the camera stops; tap button 1 or 2 to step a frame back or forward. Hold again to play. |

**With touch, as well:**

- Dragging turns the camera round and up, as `orbit_camera` does; a pinch moves it nearer once a
  platform reports two fingers.
- A strip of clip names along the bottom: tapping one blends into it.
- A timeline above the strip: dragging along it scrubs the clip, paused, with the blend bar
  following.
- Tapping the character plays a one-off clip (a wave or a jump, whatever the pack has), then
  blends back into the clip it was playing. The hit test is the mesh's box (`positions_extents`),
  projected.

Laid out from the backbuffer's size, so it works at any size and on a banded display. Nothing is
allocated per frame. Text uses a font from `apps/content/fonts`.

## Order

1. Library: frames, clips, pose and blending, with a small hand-built animated mesh in a scene
   (and in `tools/check/check.cpp`) so the regression tests cover it before any export.
2. Exporter: baking and merging by every frame.
3. The viewer app, to check the export clip by clip.
4. The new character in place of the mannequin (#301): built, `regression.sh --update`; a perf run.
5. The game example: a new app in `apps/`, its own issue.
