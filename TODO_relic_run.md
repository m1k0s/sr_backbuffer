# Relic Run: a one-button 3D runner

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
  `SR_3D_PLAY_IN_STEP`; back from a jump, slide or kick blends into `sprint`.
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

On the T-Display's 170 rows depth is hard to judge, so the character casts a round shadow
sprite on the floor: where it lands and how far it is from an obstacle read from that.

## Fog

Not needed for the game, but it would hide pieces appearing at the far plane and give each theme
its colour. sr_3d lights each vertex (or each triangle, for flat shading), so fog can be a blend
of the lit colour towards the fog colour by the vertex's depth, done where it is lit:

- **Cost:** a few multiplies a vertex, nothing a pixel. With the frame cleared to the fog colour
  (or a floor and sky in it), the far plane can't be seen.
- **Untextured meshes only.** A textured material multiplies the vertex colour by the texel, so
  fogging towards a colour would need an add per pixel; towards black it would work. The Kenney
  meshes are vertex-coloured, so this doesn't touch the game.
- **Long triangles:** the blend is interpolated straight across a triangle, so a floor quad
  spanning much of the depth fogs wrongly. Floors are split into tiles of a piece's width.
- **Flat shading** fogs a triangle in one step.
- **Sprites** don't go through the lighting, so they need a tint by depth of their own, or they
  pop in unfogged.

It is a change to sr_3d's API (where the fog's colour and range are set), so it gets a design and
an issue of its own before it is built. The game is written without it first.

## HUD

The distance and the relic count, small, in a corner, through `sr_draw_sprite` and text drawn
over the 3D in 2D. A relic picked up makes a burst of sprites where it was. The title and game
over screens are the scene itself with the character idling and text over it.

## Structure

- `apps/relic_run/game.h`: the rules, drawing nothing, as `apps/alien_march/game.h` does: the
  pieces, the obstacles, the reach windows, the speed, the score. A fixed tick and a seeded
  random number generator, so a run replays exactly from its seed and its presses.
- `apps/relic_run/app.c`: the 3D front end: the camera, the meshes, the animator, sprites, HUD.
- `apps/content/meshes/`: the re-exported character and a header for each theme's pieces.
- An Xcode target, `platformio.ini` through `SR_APP=relic_run`, as the other apps.

## Settled while building

- **The jump:** the exported `jump` doesn't lift the root bone, so the game owns the arc
  (`JUMP_TICKS`, `JUMP_HEIGHT`) and the clip plays at the speed that spans it. A hold only
  stretches a slide; it doesn't raise a jump.
- **Straight track first:** pieces placed along a straight path, the scenery off to the sides
  from a hash of each stretch. Bends are still step 6.
- **The floor** is a generated grid (grass, path, grass) recoloured each frame, water across a
  gap, not the `patch_*` meshes: those are 130 to 170 vertices a tile.
- **Obstacles from Mini Forest:** a fence (jump), water a unit long (jump), a ladder laid across
  at head height on two rocks (slide), an archery target (kick). Relics are sprites.
- **Best distance:** kept in `PLATFORM_FILES_DATA` on the desktops; a board keeps it until
  reset.
- **The camera** is fixed, as its view keeps the runner the same share of the height on any
  panel; a screen narrower than 1.2 to 1 moves it back so the runner keeps its share of the
  width.

## Open

- Mini Forest's colour map: its material isn't tagged `(Bake Vertex Colors)`, so its meshes
  are exported with texture coordinates and no texture. The app draws each in one colour until
  they are re-exported baked.
- Frame rate on the boards (step 7); scenery density (`SCENERY_STEPS`) is the first lever.
- Bends; the dungeon and arena themes.
- Fog in sr_3d, as above.

## Steps

1. ~~Re-export `character_male_g` with the clips above.~~
2. ~~A first theme's pieces (forest), with one obstacle of each kind.~~ Re-export with baked
   colours.
3. ~~`game.h` with a straight path, the controls and the obstacles.~~ `-DRELIC_RUN_AUTOPLAY=1`
   plays it for snapshots (`2` never presses).
4. ~~The 3D front end: chase camera, track pieces moving, the character and its clips.~~
5. ~~Relics, the held relic, sprites, the shadow, the HUD.~~
6. Bends, then the dungeon and arena themes.
7. Measured on the boards; then fog, if it earns its cost.
