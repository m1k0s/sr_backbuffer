# 3D blending

The design for issue 326: one premultiplied operation, dst = src + (1 - a) * dst, for alpha
blending, additive blending and fades of meshes and sprites. It is an API change, to be agreed
before it is built.

## What the caller writes

Today a material is opaque or keyed, and `sr_3d_material_t::alpha` is reserved:

```c
static const sr_3d_material_t leaves = { .ambient = ..., .diffuse_map = &leaves_keyed,
    .culling = SR_3D_CULL_NONE };
sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &light, tree, NULL, &model);
```

After, blending comes from the data. An alpha pixmap blends by its texels' alpha, a material with a
transparency blends by that, and a draw with a fade blends by it. One compositing flag makes a
material or a sprite additive:

```c
// Soft-edged leaves: an alpha pixmap (sr_backbuffer_type_alpha), each texel a premultiplied
// colour and its alpha. Texels of alpha 0 are cut out as a key's are, depth included.
static const sr_3d_material_t leaves = { .ambient = ..., .diffuse_map = &leaves_alpha,
    .culling = SR_3D_CULL_NONE };

// Glass: 70% opaque everywhere, no texture alpha needed.
static const sr_3d_material_t glass = { .diffuse = ..., .transparency = SR_FLOAT_TO_FIXED(0.3f),
    .compositing = SR_3D_DEPTH_WRITE_OFF };

// A glow: added to what is behind it. The map's colour is premultiplied by its alpha, if any.
static const sr_3d_material_t glow = { .diffuse_map = &glow_map,
    .texture_blend = SR_3D_TEXTURE_REPLACE,
    .compositing = SR_3D_DEPTH_WRITE_OFF | SR_3D_BLEND_ADD };

// A mesh fading out: its colour and its alpha scaled together, whatever its materials.
sr_3d_draw_mesh(backbuffer, z_buffer, &camera, &light, ghost, NULL, &model, .fade = fade);

// Sprites: an alpha pixmap blends; .fade is per instance; additive in compositing.
static const sr_3d_sprite_t spark = { .sheet = &spark_sheet, .size = { ... },
    .compositing = SR_3D_DEPTH_WRITE_OFF | SR_3D_BLEND_ADD };
sr_3d_sprite_instance_t sparks[] = { { &spark, { x, y, z }, frame, 0, .fade = 128 }, ... };
sr_3d_draw_sprites(backbuffer, z_buffer, &camera, sparks, count);
```

Everything blended is drawn in the order it is drawn, as everything is now. Nothing is sorted.

### What becomes public

- `sr_backbuffer_type_alpha` (`sr_backbuffer.h`): with `sr_backbuffer_type_pixmap`, a pixmap
  of 32-bit texels, a premultiplied colour and its alpha in each (see Storage). It is drawn
  from, never into. `sr_backbuffer_t` gains no field.
- `sr_alpha_texel_t` (`uint32_t`) and `sr_alpha_texel(r, g, b, a)`, which packs one from a
  straight colour, premultiplying it, for building such a pixmap in code.
- `sr_3d_material_t::transparency` replaces `alpha`: `sr_fixed_t`, 0 (the default) opaque to
  `SR_FIXED_1` invisible. It is the same size, so the struct's layout is unchanged.
- `SR_3D_BLEND_ADD`: a compositing flag for materials and sprites.
- `sr_3d_draw_mesh_args_t::fade`: `sr_fixed_t`, 0 (the default) none to `SR_FIXED_1` invisible.
- `sr_3d_sprite_instance_t::fade`: `uint8_t`, 0 none to 255 invisible. It goes in the padding
  after `flags`, so the instance stays 20 bytes (24 with 64-bit pointers).

These are transparency and fade, not opacity, because the default of a zero field must be
opaque. Otherwise an animated fade that reaches 0 would jump to fully opaque.

## The operation

Every blended pixel is

```
src = lit colour * texel (premultiplied) * (1 - fade) * (1 - transparency), fogged
a   = texel alpha * (1 - fade) * (1 - transparency), or 0 under SR_3D_BLEND_ADD
dst = saturate(src + (1 - a) * dst)
```

- **Alpha blending** (M3G's BLEND_ALPHA): texels premultiplied when exported, so modulating by
  the lit colour keeps them premultiplied at no cost. Light scales the colour, not the alpha.
- **Additive** (BLEND_ALPHA_ADD): the weight on dst is 1. The colour is still premultiplied by
  the texel's alpha, so an additive map's soft edges fade into what is behind them.
- **Fades:** colour and alpha scaled by one factor. For a lit material the colour's scale goes
  into the vertex colours, at no cost per pixel. A SR_3D_TEXTURE_REPLACE material with a fade
  is drawn as modulate with a constant colour of 1 - fade.
- **A key** stays the cheap cutout it is: no read of the destination. A texel whose alpha is 0
  is cut out as a key is, colour and depth alike, so a graded map subsumes a keyed one. Drawing
  depth alone (SR_3D_COLOR_WRITE_OFF, or a NULL backbuffer) cuts alpha 0 out of the depth, as
  it does a key.
- **Specular** on a blended textured material is scaled by a, so that a highlight doesn't show
  on a transparent texel: one more multiply per pixel, on that path only.
- **Fog** fades src towards fog * a, so a fogged translucent surface doesn't turn opaque. An
  additive one fades towards black, which is to say it fades out with distance.
- M3G's BLEND_MODULATE and BLEND_MODULATE_X2 are left out: 2 files use them.
- Vertex colour alpha is left out (the palette's alpha stays unused). Interpolating alpha would
  add an attribute to every blended vertex layout, and the corpus counts didn't need it.

## Precision on 565: 5 bits

On 565 the blend reuses `sr_blend_coverage`'s layout (`sr_coverage_spread`). Green moves up 16
bits so that one multiply weighs all three channels. That layout leaves 6 spare bits above blue
and 5 above red and green: exactly room for a weight of 0 to 32. So 5 bits is the most one
multiply allows, and 4 would cost the same and show steps in a soft particle's gradient. The
texel stores 8 bits whatever the pixel format. 565 reads it as `(a + (a >> 7)) >> 3`, which takes
255 to 32 exactly. XRGB8888 blends with all 8, in two multiplies (red with blue, then green), as
`sr_blend_coverage` does there.

A pixel blended on 565:

```
a5  = (a' * 4 + offset) >> 5         // a' = a + (a >> 7); offset as the colour's dither
d   = spread(dst)                    // one or two instructions; swapped 565 rotates
d   = (d * (32 - a5) >> 5) & MASK    // one multiply for all three channels
sum = spread(src) + d                // src packed by the existing pack/modulate code
sum = saturate(sum)                  // the carries above each channel set it to its maximum
dst = fold(sum)                      // as sr_blend_coverage folds
```

The weight is dithered from 8 bits to 5 with the colour's ordered offsets (`sr_dither_offsets`),
which the span loads anyway: one add a pixel. Truncated without it, the weight is biased, and
on smooth content at low alpha that cost 3-8 dB (see Storage). Without SR_DITHER it is
truncated.

The saturation is always there, not only for additive. A dithered src at its top can carry
too, and a second set of loops for additive would double the code for a few instructions a
pixel. Whether that holds is the first thing to measure.

Colours premultiplied in 8 bits and then stored as 565 keep little precision at low alpha. That
loss is where it shows least, because a texel that faint barely changes its pixel.

## Storage

An alpha pixmap's texel is 32 bits, the pixel format's colour premultiplied and an 8-bit alpha
together, read in one load:

```
565 builds:       bits 0-15 the 565 pixel (swapped where the build is), bits 16-23 alpha
XRGB8888 builds:  the pixel, alpha in its spare top byte
```

Only alpha pixmaps have it, so opaque and keyed textures and their scanlines are unchanged. The
choice was measured, in quality and in time.

**Quality.** Ten textures with graded alpha, of every kind among the corpus's 131, were
composited over a smooth gradient and a checker as the device draws them. The blend works
at 8 bits from each format's stored texel and weight, and is dithered into 565 with
`sr_dither_offsets`. Each format was also tried with its texture error-diffused (Floyd-Steinberg)
when stored, which the converter can do offline. The score is PSNR against the exact blend,
after a 4x4 box blur, the dither's period, which is what the eye averages on a panel. Blurred
PSNR in dB:

| Texture | Ideal | 565A8 | 4444 | 4444, texture dithered | 565A8, texture and weight dithered |
|---|---|---|---|---|---|
| Glow panel | 57.4 | 48.8 | 44.8 | 48.7 | 56.5 |
| Haze at low alpha | 55.5 | 39.3 | 32.1 | 44.8 | 49.7 |
| Soft particle | 58.1 | 46.4 | 42.2 | 47.8 | 57.0 |
| Foliage | 54.1 | 45.3 | 44.9 | 48.1 | 52.2 |
| Graded, colourful | 54.0 | 42.6 | 38.5 | 39.6 | 51.0 |
| Glow | 57.8 | 51.2 | 47.2 | 48.3 | 56.0 |
| Foliage | 55.1 | 46.0 | 46.1 | 48.8 | 52.8 |
| Alpha authored in 4 bits | 56.6 | 44.3 | 45.8 | 50.6 | 54.6 |
| Two with fine detail | 42.2, 37.1 | 42.0, 36.2 | 41.4, 35.6 | 41.6, 36.2 | 42.1, 37.0 |

Dithering changes the comparison. A dithered 4444 texture matches or beats 565A8 with a
truncated weight on half of them, and loses its bands, though it turns visibly grainy: the
error diffused at 4 bits shows as speckle. Most of 565A8's loss was its weight's truncation from
8 bits to 5, a bias that dithering the weight removes (see Precision). With that and its texture
dithered too, 565A8 comes within about 1 dB of the ideal on most textures and leads dithered
4444 by 2.5-11 dB. Textures with fine detail come out the same in every format. 5551 is a key:
soft edges go. The sheets are in `../sr_backbuffer_patches/blending_formats/` (`dither_*`, panels
in the table's order).

So the converter error-diffuses an alpha pixmap's colour when it stores it, premultiplied by
its alpha.

**Time.** A throwaway app (`../sr_backbuffer_patches/blend_bench/`) timed a textured span's
fetch and blend per pixel, with the destination in internal RAM as a band's is (Waveshare V1,
ns a pixel, best of 7):

| Texture and walk | Plane: 565 + A8 | 32-bit 565A8 | 4444, colour in 565's places | 4444 |
|---|---|---|---|---|
| 64x64, any walk (in cache) | 180 | 176 | 235 | 285 |
| 256x256 PSRAM, along rows | 213 | 219 | 257 | 307 |
| 256x256 PSRAM, rotated 30 degrees | 238 | 242 | 271 | 321 |
| 256x256 PSRAM, minified 3x, rotated | 612 | 567 | 493 | 543 |
| 256x256 PSRAM, down columns | 1090 | 603 | 666 | 716 |
| 256x256 flash, minified 3x, rotated | 1167 | 1101 | 793 | 834 |
| 256x256 flash, down columns | 2381 | 1211 | 1232 | 1250 |

Where texels hit the cache (small maps, magnified, near 1:1), the work per pixel decides, and
a 565 colour that needs no unpacking wins: A8 is 25-33% faster than the best 4444. Where they
miss, misses decide. A separate plane doubles them and costs up to 1.8 times a single stream,
which rules it out. The 32-bit texel misses as often as 4444 down columns, and more only when
minified, where twice the bytes a texel means fewer texels a line: 15% slower in PSRAM, 39% in
flash. Sprites are drawn along a texture's rows, and the 3D test content's textures are mostly
near 1:1, so the cached case is the common one. sr_3d has no mipmaps, so a big texture far away
is the 32-bit texel's worst case.

The cost is memory: 4 bytes a texel against 2 for 4444, so a 512x512 map takes 1 MB of PSRAM
or flash against 512 KB. 4444 with its colour in 565's places stays the fallback, behind the same
type, if memory or minified content says so. It would be one more blended texel read, not a
change to the API.

The app's absolute times include a blend not yet tuned (a constant weight costs about 96 ns
over an opaque copy). Comparing formats with each other holds; the cost of blending against
opaque drawing is measured again in the perf suite.

Asset packs gain a texture kind, `SR_ASSETS_TEXTURE_ALPHA`, of 4-byte texels stored as 565
swapped and alpha, converted as the pack loads in other builds, as pixmaps are now: a new pack
version. `m3g_to_header.py` and the pack writer choose by what the texture's alpha
holds:

| Texture alpha | Becomes |
|---|---|
| none, or all 255 | an opaque pixmap |
| only 0 and 255, and the appearance doesn't blend | a keyed pixmap, as now (no read of dst) |
| graded, and the appearance blends | an alpha pixmap |
| graded, and the appearance doesn't blend | keyed at M3G's alpha threshold, as now |

M3G's Material diffuse alpha becomes `transparency`, BLEND_ALPHA_ADD becomes `SR_3D_BLEND_ADD`,
and a node's alpha factor becomes the draw's `fade`. That last one waits on the scene graph
(issue 327) to have nodes to carry it. Until then the converter bakes a constant alpha factor
into the material and reports an animated one, as it reports what it drops now.

2D draws of an alpha pixmap (`sr_draw_pixmap` and friends) blend by its alpha too, so that the
type means the same in both headers. The unscaled and nearest paths come with this change. The
bilinear path follows as its own issue: weighing four texels' alpha is its own design.

## How it is drawn

The keyed path is the pattern. A mesh with a blended submesh goes to `sr_3d_emit_apart`. There
its copy of the material is marked for a blended scanline function, swapped in out of line under
`SR_NEVER_TAKEN`, as `sr_3d_keyed_scanline` does. So opaque meshes' prepare compiles as it does
now, which matters because a change near the triangle loop cost unrelated meshes 1-3% before.
Sprites gain an `SR_3D_SPRITE_ALPHA` format beside `_KEYED` and `_PIXMAP` in
`sr_3d_sprite_pixels`.

Scanline count: kinds (8) times perspective (2) times depth modes (4) is 64 opaque functions
now. A full blended set would add as many again, in IRAM where it is `SR_HOT`. The proposal
takes the depth mode as a run-time flag in the blended loops, tested per pixel, so the blended
set is 16 functions. A destination read and a multiply per pixel dwarf a predictable branch.
Measure that against specialising the two common modes (test with write, test without write).

Where the alpha comes from is the one other split:

- **Constant per draw:** an untextured or opaque-map material with a transparency or fade, and
  additive. a is worked out once per triangle, and src can be premultiplied in the vertex
  colours.
- **Per texel:** an alpha pixmap. Its texel read is a 32-bit load in place of a 16-bit one,
  and a multiply by the constant when there is also a fade or transparency.

## Order

Things are drawn in the order given, blended or not, as now. That leaves the library's
invariants alone: call order in a batch, strip order in a split mesh, and the same pixels for
any bands or threads. M3G draws by layer and otherwise in no set order, and 85% of blended
appearances in the corpus still write depth. So the caller's order is enough to start with:
opaque before blended, then by layer. The scene graph (issue 327) draws its nodes that way. A
mesh with both opaque and blended submeshes has them ordered by the converter, opaque first.
Sorting by depth can come later as its own issue, in the scene graph rather than in
`sr_3d_draw_mesh`.

The alternative was for sr_3d to hold blended submeshes back to the end of their batch. That
costs memory per frame and a second pass, and makes the order of what is drawn depend on what
it is drawn with. Rejected.

## Banding, recording and threads

- A blended pixel reads only its own band's pixels, drawn earlier in the same frame in list
  order. Replay into a band therefore gives the same pixels as the whole frame, and threads
  split rows, never a pixel's history. `3d_scene_bands1`, `3` and `8` must still match, with a
  blended scene among them.
- A band pixmap keeps nothing between frames, and a banded frame draws every pixel before 3D
  (the clear, the border). So the destination a blend reads is always this frame's. That is
  already a rule of banded displays; blending is the first thing in sr_3d to depend on it.
- A batch's record hashes what it reads by pointer. An alpha pixmap's texels are covered by its
  version. `transparency` is in the material, which is hashed already. The draw's `fade` and
  the instances' `fade` go into `sr_3d_draw_mesh_add` and `sr_3d_draw_sprites_add`, or a band
  whose only change is a fade would be skipped.
- Picking a sprite (`sr_3d_pick_sprite`) skips texels of alpha 0, as it skips the key.

Nothing new is allocated per frame. The texels belong to the texture, and the scanlines need no
scratch.

## Cost on the ESP32

Every board is banded, and bands are in internal RAM, so reading the destination is a 16-bit
load from SRAM, not PSRAM. A whole-frame 565 backbuffer is internal too. The blend adds about a
dozen instructions a pixel to the store: the load, spread, multiply, shift, mask, add, saturate
and fold. The guess is 1.5 to 2 times an opaque textured pixel. To be measured, not assumed:

- Perf suite cases (`tests_perf.c`) for a blended textured cube with an alpha pixmap, a faded
  untextured mesh, additive sprites and alpha sprites, each beside its opaque twin. A 256x256
  alpha map walked down its columns and minified, the 32-bit texel's worst cases.
- `codegen.txt` gains the blended loops; the opaque loops must not move.
- `sr_3d_prepare_mesh_emit`'s entry and loop compared with master's, and the opaque prepare
  timed.

## Tests

- A scene of its own in `apps/demo` (`tests_3d_blending.c`): rows of alpha, additive and fading
  meshes and sprites over a checker. That covers alpha 0, graded and 255 texels, depth write on
  and off, fog, specular, a depth-only pass of an alpha pixmap, and every pixel format through
  `configurations.txt`. Its golden hashes are new. No other scene's change, since no current
  material blends.
- An examples-style check that the converter's alpha, key and opaque choices match the table
  above for small synthetic textures.

## To settle

1. Fade per draw call for meshes (`args.fade`) and per instance for sprites. The alternative is
   a fade in the material, which would need a copy of a PROGMEM material per fading instance.
   Recommended: as above.
2. Blended loops with the depth mode at run time (16 functions) against fully specialised (64).
   Recommended: run time, unless the device says otherwise. Sprites (step 2): it did. One
   function a format, inlining the pixel loop once per depth mode, was 5-17% faster on the
   ESP32 than the mode at run time, for about 11 KB of flash; fade, fog and add stay run-time
   flags. Meshes (step 3): they didn't. 13 functions, one a kind and projection, with the depth
   mode and the key at run time, against a copy of the loops for each mode: from 4.6% slower to
   1.9% faster, mixed, and 118 KB of flash rather than 141 (GCC unswitches the flags either way).
   Run time. Blending costs 1.3 to 2.5 times the opaque fill (1.5 for a perspective-correct lit
   texture). The blended arm sits beside the opaque store, not inside it, but still moves 39 of
   the other depth modes' opaque loops by a few instructions each way: the default mode's don't
   move, and the opaque fills time within 1.5% of master's. The prepare of 64 small meshes, most
   out of view (crates 64 prepare), takes 24% to 45% longer on two boards, about 1 ms of a 75 ms
   frame, though the same on the Mac and whatever the pads: placement in flash, not moved by
   emptying the blended scanlines or putting them last. Other scenes' prepare is within 3%.
3. 2D alpha pixmaps in the same change (unscaled and nearest), bilinear later. Recommended: yes,
   so the type means one thing.
4. Alpha pixmaps of 32-bit texels, 565 and an 8-bit alpha, rather than 4444 (half the memory,
   faster only minified) or a separate plane (ruled out by its misses). Recommended: 32-bit,
   with 4444 kept as the fallback. See Storage. Meshes (step 4): 10 more blended functions, an
   alpha map's, one a textured kind and projection, and 2 of depth alone, each 4 modes. An alpha
   map's fill takes 1.01 to 1.06 times step 3's blended one, the same with a transparency too;
   its depth alone as a keyed map's. A 256x256 map in PSRAM, against an opaque one of that size:
   1.37 times down its columns and 1.57 minified 3 times, as on a 16x16 map, so the 32-bit
   texel's misses don't show there. 4444 isn't needed for speed.
