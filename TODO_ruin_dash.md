# Ruin Dash: a one-button 3D runner

The design for issue 306: a small 3D game in `apps/` built on the skinned, animated character.
The name is a working title.

The character runs by itself along a winding path through a forest, a dungeon and an arena. The
player presses the one button to get past what comes: a jump over a gap, a slide under a beam, a
kick through a crate. A mistake ends the run. Relics along the way add to the score, and the run
gets faster the further it goes.

What it shows off of the library: a skinned character that never stops moving and blends
between clips, an object held in its hand, a world of meshes that moves towards a chase camera,
depth-tested sprites for pickups and effects, and a HUD on top.

## Decided

- **Genre:** an endless runner. The character runs forward on its own on a single path, with no
  steering and no lanes. The first hit ends the run.
- **Controls:** one verb. A press does what the next obstacle needs. See Controls.
- **Camera:** behind and above the character, looking down the path.
- **Art:** Kenney's CC0 packs: Mini Characters for the runner, and Mini Forest, Mini Dungeon and
  Mini Arena for the world, exported by `MeshExporter.cs` with their colour maps baked into
  vertex colours. Matte materials, no specular.
- **Clips:** any the character has can be exported. See Animation.

## Controls

Button 1 is the whole game: BOOT on every board, space on the desktops, a touch anywhere where
there is a touch screen. The game acts on the press itself, never on a release or a hold
threshold, so a press is never late.

A press does the action of the obstacle in reach, and its timing decides whether it works:

| Obstacle            | Action  | Clip           | Missed                 |
|---------------------|---------|----------------|------------------------|
| Gap, broken floor   | jump    | `jump`         | `fall`                 |
| Low wall, spikes    | jump    | `jump`         | `die`                  |
| Beam at head height | slide   | `crouch`       | `die`                  |
| Crate, barrel       | kick    | `attack_kick`  | `die`                  |
| Nothing in reach    | jump    | `jump`         | (relics in the air)    |

- An obstacle is in reach over a window of distance before it. A press before the window is a
  jump, and the jump has to clear what comes; a press inside it is the obstacle's action.
- Holding the button stretches the action: a slide lasts while it is held, up to the longest
  beam. Whether a hold also raises a jump is open.
- Each kind of obstacle has its own silhouette, so the player knows what a press will do before
  pressing.
- A second button, a touch position or tilt only add something optional. On the Waveshare, tilt
  might lean the camera.

## Animation

The character is `character_male_g`, re-exported with the clips the game uses. At 7 bones and
16 bytes a bone a key frame, each clip costs about 1 KB for every 10 key frames. The names below
are the clips' as listed so far; the export uses the Animation component's.

| Clip          | Plays                                                   |
|---------------|---------------------------------------------------------|
| `idle`        | title screen, game over                                 |
| `sprint`      | the run itself; it never stops during play              |
| `walk`        | the run's first seconds, blending into `sprint`         |
| `jump`        | once (`SR_3D_PLAY_ONCE`) for each jump                  |
| `crouch`      | the slide, held while it lasts                          |
| `attack_kick` | once for each kick                                      |
| `fall`, `die` | the end of a run                                        |
| `emote_yes`   | a new best distance at game over                        |

- Every change blends through `sr_3d_animator_play`. `walk` to `sprint` uses
  `SR_3D_PLAY_SYNCED`; back from a jump, slide or kick blends into `sprint`.
- The exported `jump` is marked as looping. The game plays it once, and the jump's air time has
  to match the clip's length, or the clip has to play faster as the run speeds up. Which one is
  open.
- `sr_3d_skin_bone_transform` puts the last relic picked up in the character's hand.
- Later, if the game wants them: `interact_*` at gates, `holding_*`, `drive` for a cart ride.

## World

- **Track pieces:** the path is a chain of pieces of equal length, each a floor, its scenery and
  at most one obstacle or group of relics. A theme (forest, dungeon, arena) is a set of pieces
  from its pack. Pieces turn left or right as well as run straight, so the path winds.
- **The character stays at the origin.** The pieces move towards it and the one behind the
  camera goes to the far end of the chain. 20.12 fixed point holds about ±524,000 units, so the
  world can't keep a position that grows with the distance run. The distance is an integer of
  its own.
- **Draw distance:** a fixed number of pieces ahead, with the far plane at the end of the last.
  Bends and walls hide the next piece coming in; without fog, open ground shows it appear.
- **Memory:** each mesh is in flash once; a piece is a list of placements. Nothing is allocated
  per frame.
- **Patterns:** obstacles come in short designed patterns, not one at a time at random, chosen
  by a seeded random number generator from those the current difficulty allows. At the top
  speed a player still has a fixed least time to react, which sets the reach window.

### Difficulty

| Distance   | What changes                                |
|------------|---------------------------------------------|
| 0 to 200   | one kind of obstacle at a time, slow        |
| 200 to 500 | every kind, closer together                 |
| 500 to 1000| patterns of two or three, tighter timing    |
| 1000 on    | faster, the hardest patterns                |

## Camera

Behind and above the character, looking down the path, turning with it through the bends. As
alien_march_3d does, it picks its pitch and distance from the panel, so the character stays the
same size near the bottom of the screen on 320x170 and on 368x448 alike. It may bob a little with
the run and follow a jump part of the way up.

On the T-Display's 170 rows depth is hard to judge, so the runner, the obstacles, the arrows and
the relics cast a shadow straight down, an oval on the floor: where the runner lands and how far
ahead each thing is read from that, things in the air above all. Those standing on the floor
hide all of theirs but a band at their feet.

## Fog

Built (`sr_3d_fog_t`, the optional `.fog` of the mesh and sprite draw calls): it hides pieces
appearing at the far plane and gives each theme its colour. A mesh is fogged at each vertex, a
flat triangle at its middle, a sprite at its position; textured materials aren't. ruin_dash
fogs from 7 units to 17 along the view and clears to the fog's colour, so the world fades into the
sky. Long triangles fog wrongly, so the floor is in rows half a unit long.

## HUD

The distance and the relic count, small, in a corner, through `sr_draw_sprite` and text drawn
over the 3D in 2D. A relic picked up makes a burst of sprites where it was. The title and game
over screens are the scene itself with the character idling and text over it.

## Structure

- `apps/ruin_dash/game.h`: the rules, drawing nothing, as `apps/alien_march/game.h` does: the
  pieces, the obstacles, the reach windows, the speed, the score. A fixed tick and a seeded
  random number generator, so a run replays exactly from its seed and its presses.
- `apps/ruin_dash/app.c`: the 3D front end: the camera, the meshes, the animator, sprites, HUD.
- `apps/ruin_dash/resources/ruin_dash.srpack`: the pieces, exported from Unity as an asset pack;
  `make_pack_reference/` holds their headers, to check an export against.
- An Xcode target, `platformio.ini` through `SR_APP=ruin_dash`, as the other apps.

## Settled while building

- **The jump:** the exported `jump` doesn't lift the root bone, so the game owns the arc
  (`JUMP_TICKS`, `JUMP_HEIGHT`) and the clip plays at the speed that spans it. A hold only
  stretches a slide; it doesn't raise a jump.
- **Bends** are arcs, not corners: a straight of 8 to 32 units (2 to 16 from 300), then 30 to
  90 degrees at a radius of 18 to 30 units, turning whichever way keeps the heading within 90
  degrees of the start, so the path never doubles back. The rules see a line; `game_heading`
  gives only the way it heads. The app lays the track out from the runner each frame, a sample
  a row, and places the floor's vertices, obstacles, relics and scenery from it. The camera
  heads as the track does 3 units ahead, along the chord to 6, so a bend stays in view on the
  narrowest panel. Inside a bend the grass reaches only to the bend's centre, so it can't
  fold. An impostor's frame is its turn plus the track's, less the camera's.
- **The floor** is a generated grid recoloured each frame, water across a gap, not the
  `patch_*` meshes: those are 130 to 170 vertices a tile. Ten columns (grass in bands, a mossy
  verge, two stone slabs laid as bricks), each row one strip, so quads share their vertices.
- **Scenery** in two layers from a hash of each stretch: plants and rocks lining the verge every
  unit, trees, tents and flags behind every two. All of it is impostors (Frame rate).
- **Obstacles from Mini Forest:** a fence (jump), water a unit long (jump), a ladder laid across
  at head height on two rocks (slide), an archery target (kick), and from 180 m an archer beside
  the path, shooting high from a rock (slide) or low (jump). Relics are sprites.
- **Best distance:** kept in `PLATFORM_FILES_DATA` on the desktops; a board keeps it until
  reset.
- **Portrait** on every screen (`app_config_t::orientation`), as one path fits a tall screen.
- **The camera** is fixed, the same on every panel: 2.8 units up, 20 degrees down, as Temple
  Run's shallow view, placed so the floor meets the bottom edge 0.6 units behind the runner
  (`camera_place`). Everything is drawn to 16 units and fogged into the sky before then. Left
  and right are what the panel gives. The text keeps above the runner, which is at the bottom.

## Frame rate

Measured at beebda2 with `-DRUIN_DASH_AUTOPLAY=1 -DREPORT_FPS=1`, 60 to 90 seconds of a run
from the start (`tools/board.py <env> --app ruin_dash --flags "..." --grep '^fps:'`; debian's
boards through `tools/ci.py --board <env>` with the same arguments). Frames a second, every 2 s:

| Board                       | Panel   | Range     | Mostly   |
|-----------------------------|---------|-----------|----------|
| Waveshare V2                | 368x448 | 10 to 21  | 11 to 14 |
| T-Display-S3-AMOLED V1      | 536x240 | 11 to 22  | 14 to 17 |
| T-Display-S3-AMOLED touch   | 536x240 | 10 to 26  | 12 to 20 |
| T-Display-S3                | 320x170 | 15 to 22  | 16 to 19 |

The goal is 30 on every board.

**Where it goes**, on the Waveshare V2, timed around each part of `app_frame` with
`platform_micros` and with `SR_3D_PROFILE_COUNTERS`, averaged over 2 s:

- Recording the frame (game, floor, runner, obstacles, scenery, sprites) costs under 1 ms.
  Nearly all of it is the banded draw: `sr_display_wait` about 55 ms, `sr_display_present`
  about 50 ms.
- A frame draws 24 to 29 meshes in view: 9 to 11 thousand triangles, 4 thousand of them
  facing, 9 to 11 thousand lit vertices, 1,000 to 1,900 triangles of at most 4 pixels each way,
  and 150 to 210 thousand pixels, about one layer of the screen. It is bound by geometry, not
  pixels: the T-Display's third of the pixels is only 30% faster.
- Triangles a mesh: tent 1,001, runner 1,033, archer 658, fence 387, rocks_low 359, rocks_high
  355, tree_high 327, stones 265, ladder 244, tree 236, target 211, flag 182, plant 179.
  Scenery, about 20 pieces in view, is most of a frame.

Scenery's reach, on the Waveshare V2, mean (least to most):

| Scenery drawn to | fps                |
|------------------|--------------------|
| 26 units (now)   | 13.9 (10.9 to 21.2)|
| 18 units         | 16.4 (11.9 to 27.8)|
| 13 units         | 19.0 (13.4 to 34.4)|
| none             | 35.9 (20.2 to 50.9)|

So scenery within 13 units costs about 25 ms a frame and from 13 to 26 about 19 ms. Cutting
only the far pieces gets the V2 to about 19; the near ones have to cost less too.

### A closer, higher camera first

Tried before settling on impostors: a camera that looks down steeply enough that the top of the
screen meets the floor, not the sky, so the draw distance ends where the view does and nothing
can be seen appearing. On the Waveshare V2, eye and target as (y, z), mean fps (least to most):

| Camera                         | Draws to | fps                 |
|--------------------------------|----------|---------------------|
| eye 1.5, 2.4; target 0.2, -2.5 | 26       | 13.9 (10.9 to 21.2) |
| A: eye 2.4, 1.6; target 0, -2.5 | 18      | 17.5 (13.1 to 27.5) |
| C: eye 2.2, 1.4; target 0.1, -2.2 | 16    | 19.1 (14.1 to 29.8) |
| D: eye 2.6, 1.4; target 0, -2.0 | 12      | 24.7 (17.0 to 37.9) |

- The game still reads: at 8 units a second, the top speed, 12 units ahead is 1.5 s.
- Tall scenery just past the draw distance pops in at the top edge: scenery should reach a few
  units further than the floor.
- On 536x240 these cameras cut the runner off at the bottom: each panel's target needs placing
  so the runner keeps its place, as `resize` does for narrow screens.
- The camera alone gets the V2 to about 25. Fewer near pieces, a lighter tent, and fog where the
  view does reach the far plane are the next levers; impostors only if those aren't enough.

### Portrait

Portrait on every board (`app_config_t::rotation` 90 on the landscape panels: 240x536, 170x320;
the Waveshare's 368x448 already is) fits a runner on one path: the runner can't be cut off at
the sides, and the side scenery mostly drops out of view. The camera is then set by what must
be seen top to bottom: the runner's shadow just above the bottom edge and the farthest
distance at the top edge. Left and right are what the panel gives, so `resize` no longer moves
the camera back on narrow screens (`CAMERA_ASPECT`), which on the V2 had pushed it 1.46 times
further back. Camera D, mean fps (least to most):

| Board        | Shape                              | fps                 |
|--------------|------------------------------------|---------------------|
| AMOLED V1    | landscape 536x240                  | 25.2 (16.1 to 35.0) |
| AMOLED V1    | portrait 240x536, no moving back   | 28.2 (19.4 to 39.0) |
| Waveshare V2 | 368x448, no moving back            | 30.7 (21.0 to 38.5) |

So portrait with a steep camera is about 30 without impostors. Built as Settled while building
says (the view to 11 units, drawn to 13), mean fps (least to most), 80 s of autoplay:

| Board                     | Panel, upright | fps                 |
|---------------------------|----------------|---------------------|
| T-Display-S3              | 170x320        | 36.6 (25.1 to 49.2) |
| T-Display-S3-AMOLED V1    | 240x536        | 32.3 (21.0 to 40.7) |
| T-Display-S3-AMOLED touch | 240x536        | 32.2 (20.5 to 43.8) |
| Waveshare V2              | 368x448        | 23.8 (17.0 to 37.7) |

The view to 9 units gets the V2 only to 27.6 (19.3 to 40.0) and the player 1.1 s at the top
speed rather than 1.4, so it stays at 11. The V2, the widest view, is the one short of 30:
lighter near scenery or impostors next.

### The shallow camera, fog and fuller scenery

The look then changed (Settled while building): a shallow camera, fog, a fuller floor and the
path lined with scenery, about 15 thousand triangles a frame. The Waveshare V2 fell to 7.4.
`SR_3D_PROFILE`'s stages put it in setting up and walking triangles (about 86 ms), not pixels
(about 17). Lighting flat, taller bands and a shorter reach for the small pieces each gained
under 1 fps; the edge layer alone, about 35 small meshes, cost 68 ms.

### Scenery as sprite impostors

Built: each scenery mesh is drawn once at start-up into a keyed pixmap, seen through the
camera's pitch from far off with a narrow view, at 8 turns, lit by the game's light: a sprite
sheet of a frame a turn, 64 pixels for the edge's pieces and 128 for trees and tents (about
1.2 MB of PSRAM). A piece is a sprite centred on it at the frame of its turn. Sprites have one
depth, so they are painted back to front straight after the floor, with no depth, and the
meshes drawn over them: scenery stands far enough out that, as far ahead as it shares the
screen with the path, it is off the screen's side. Mean fps over 80 s (T-Display-S3 60 s):

| Step                                   | Waveshare V2 | T-Display-S3 |
|----------------------------------------|--------------|--------------|
| meshes                                 | 7.4          | 10.9         |
| the edge as impostors                  | 12.9         | 19.8         |
| all scenery as impostors               | 15.7         | 27.4         |
| the floor a strip a row                | 18.2         |              |
| the sprites without depth              | 20.4         | 29.9         |

- Drawn to 15 units, fogged from 6, gains nothing (18.2 either way): what is far is cheap now.
- Fog on the sprites costs about 2 ms; testing or writing their depth 4 to 6.
- With no scenery the V2 is at 29: the floor, the runner, the obstacles and sending the frame.

## Open

- The frame rate: 20 on the Waveshare V2, short of 30. The AMOLED boards not yet measured
  with the new look.
- The dungeon and arena themes: issues 363 and 364, after meshes ship as binary files (issue
  362).
- Bends cost nothing measurable: on the Waveshare V2, 80 s of autoplay, 19.3 (12.7 to 24.5)
  with them and 18.2 (12.6 to 25.3) without, within a run's spread.

## Steps

1. ~~Re-export `character_male_g` with the clips above.~~
2. ~~A first theme's pieces (forest), with one obstacle of each kind.~~ Re-exported with baked
   colours (8e1c160).
3. ~~`game.h` with a straight path, the controls and the obstacles.~~ `-DRUIN_DASH_AUTOPLAY=1`
   plays it for snapshots (`2` never presses).
4. ~~The 3D front end: chase camera, track pieces moving, the character and its clips.~~
5. ~~Relics, the held relic, sprites, the shadow, the HUD.~~
6. ~~Measured on the boards (Frame rate). Portrait, with the camera placed from the shadow
   and the farthest distance.~~
7. ~~A shallow camera, fog and fuller scenery (issue 361), the scenery as impostors.~~
8. ~~Bends.~~
9. The Waveshare V2 at 30 fps. The themes follow in issues of their own.
