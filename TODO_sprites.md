# Sprites: sprite sheets in 2D, billboards in 3D

A sprite is an image, or one frame of a sprite sheet, drawn as a rectangle facing the screen. In
2D it is placed at a point on the screen. In 3D it is placed at a point in the world, as M3G's
`Sprite3D`, drawn at that point's depth and depth tested against the meshes.

Today neither works well. `sr_draw_image` crops an image by the image's own scissor, which is
shared state: drawing one sheet at two frames in a deferred or recorded frame means two copies of
the image. And sr_3d has no cut-out surface at all, as textured triangles ignore the chroma key.
A billboard is drawn by projecting by hand and calling `sr_draw_image`, with no depth test, and
flushing the deferred meshes partway through the frame.

So sr_backbuffer.h gains the sprite sheet and a 2D sprite draw, and sr_3d.h draws sprites from the
same sheets, queued and ordered with its meshes.

## What the caller writes

```c
// A sheet of 12 frames, 32 by 32 pixels, 4 to a row, 1 pixel apart.
static const sr_sprite_sheet_t explosion_sheet = {
    .image = explosion_pixmap, .w = 32, .h = 32, .stride_x = 33, .stride_y = 33,
    .columns = 4, .count = 12 };
// A single image is a sheet of one frame: the image's scissor rect.
static const sr_sprite_sheet_t tree_sheet = { .image = tree_pixmap };
```

2D, with the top-left corner at (x, y), as `sr_draw_image` places an image:

```c
sr_draw_sprite(bb, SR_CLIP_CHECKED_NONE, x, y, &explosion_sheet, frame);
sr_draw_sprite(bb, SR_CLIP_CHECKED_NONE, x, y, &hero_sheet, frame, .flags = SR_SPRITE_FLIP_X);
sr_draw_sprite(bb, SR_CLIP_CHECKED_NONE, x, y, &icon_sheet, 3, .w = 64, .h = 64);  // scaled
```

3D, with sprites given in an array so that hundreds of particles are one call:

```c
static const sr_3d_sprite_t tree = {
    .sheet = &tree_sheet,
    .size = { SR_FLOAT_TO_FIXED(2.0f), SR_FLOAT_TO_FIXED(3.0f) },  // world units
    .anchor = SR_3D_SPRITE_BOTTOM };
static const sr_3d_sprite_t explosion = {
    .sheet = &explosion_sheet,
    .size = { SR_INT32_TO_FIXED(1), SR_INT32_TO_FIXED(1) },
    .compositing = SR_3D_DEPTH_WRITE_OFF };
static const sr_3d_sprite_t label = { .sheet = &label_sheet };     // size 0: unscaled

sr_3d_sprite_instance_t sprites[] = {
    { &tree, { x0, y0, z0 } },
    { &explosion, { x1, y1, z1 }, .frame = f },
    { &label, { x2, y2, z2 } },
};
sr_3d_clear(bb, z_buffer, SR_PIXEL_BLACK);
sr_3d_draw_mesh(bb, z_buffer, &camera, &light, terrain, NULL, &model);
sr_3d_draw_sprites(bb, z_buffer, &camera, sprites, 3);
sr_display_wait(display);       // prepares the meshes and the sprites
```

## sr_backbuffer.h

```c
typedef struct
{
    const sr_backbuffer_t* image;   ///< The image: a pixmap or a bitmap.
    int16_t x;                      ///< Frame 0's left column in the image.
    int16_t y;                      ///< Frame 0's top row in the image.
    int16_t w;                      ///< A frame's width, or 0 for one frame: the image's scissor rect.
    int16_t h;                      ///< A frame's height.
    int16_t stride_x;               ///< From one frame's left column to the next one's, or 0 for w.
    int16_t stride_y;               ///< From one row of frames to the next, or 0 for h.
    uint16_t columns;               ///< Frames in a row, or 0 for every frame in one row.
    uint16_t count;                 ///< How many frames there are, or 0 for 1.
} sr_sprite_sheet_t;

#define SR_SPRITE_FLIP_X 0x1    // mirror left to right
#define SR_SPRITE_FLIP_Y 0x2    // mirror top to bottom

typedef struct
{
    uint32_t frame;     ///< The frame: sr_draw_sprite()'s last positional argument.
    int16_t w;          ///< The width to draw at, or 0 for the frame's.
    int16_t h;          ///< The height to draw at, or 0 for the frame's.
    uint8_t flags;      ///< SR_SPRITE_FLIP_X and SR_SPRITE_FLIP_Y.
    sr_pixel_t color;   ///< The colour of a bitmap's set bits.
} sr_draw_sprite_args_t;

void sr_draw_sprite_with_args(sr_backbuffer_t* backbuffer, uint16_t checked, int16_t x, int16_t y, const sr_sprite_sheet_t* sheet, sr_draw_sprite_args_t args);
#define sr_draw_sprite(backbuffer, checked, x, y, sheet, ...) ...   // SR_ARGS, .frame first

static inline void sr_sprite_sheet_frame(const sr_sprite_sheet_t* sheet, uint32_t frame, int16_t* x, int16_t* y, int16_t* w, int16_t* h);
```

- Frames run along a row, then down to the next, from frame 0 at (x, y):
  ```
  (x, y)
     +----+ +----+ +----+ +----+    columns = 4
     | 0  | | 1  | | 2  | | 3  |    stride_x = w + gap
     +----+ +----+ +----+ +----+
     +----+ +----+ +----+ +----+    stride_y = h + gap
     | 4  | | 5  | | 6  | | 7  |
     +----+ +----+ +----+ +----+
  ```
  A sheet holding several animations, one a row, is a sheet each with its own y. `frame` is
  asserted under `count`, and every frame inside the image.
- `sr_sprite_sheet_frame()` gives a frame's rect in the image, for both draws and for callers
  that need a frame's size (hit tests). It is the one place the formula lives.
- `sr_draw_sprite` draws as `sr_draw_image` does: the chroma key and bitmaps alike, nearest pixel
  when scaled, 1:1 blits when not. Flipping only changes which way the source is read: the 1:1
  pixmap blit reads a row backwards for X and steps rows backwards for Y, and the scaled path
  swaps the U or V of the corners it interpolates.
- Recorded, it is an image record (`sr_record_image_t` copies the image, scissor and all) with
  the frame's rect as the copy's scissor, and the flags. The sheet itself isn't kept, so it can
  change after the call; the image's pixels must stay until the frame is presented, as now.
- `sr_draw_image` keeps cropping by the image's scissor.

## sr_3d.h

```c
#define SR_3D_SPRITE_CENTER 0   // the sprite's centre is at its position (M3G)
#define SR_3D_SPRITE_BOTTOM 1   // the middle of its bottom edge is: trees, characters, signs

typedef struct
{
    const sr_sprite_sheet_t* sheet; ///< Its image or sprite sheet.
    sr_fixed_t size[2];             ///< Its width and height in world units, or 0 for unscaled: the frame's size in pixels at any distance.
    uint8_t anchor;                 ///< SR_3D_SPRITE_CENTER (0) or SR_3D_SPRITE_BOTTOM.
    uint8_t compositing;            ///< SR_3D_DEPTH_TEST_OFF and SR_3D_DEPTH_WRITE_OFF, as sr_3d_material_t::compositing.
    sr_pixel_t color;               ///< The colour of a bitmap's set bits.
} sr_3d_sprite_t;

typedef struct
{
    const sr_3d_sprite_t* sprite;   ///< The sprite.
    sr_fixed_t position[3];         ///< Where its anchor is, in world space.
    uint16_t frame;                 ///< The frame of its sheet.
    uint8_t flags;                  ///< SR_SPRITE_FLIP_X and SR_SPRITE_FLIP_Y.
} sr_3d_sprite_instance_t;

void sr_3d_draw_sprites_with_args(sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_sprite_instance_t* sprites, sr_3d_draw_sprites_args_t args);   // .count, .run
void sr_3d_prepare_sprites_with_args(sr_3d_triangle_list_t* list, sr_backbuffer_t* backbuffer, sr_3d_z_buffer_t* z_buffer, const sr_3d_camera_t* camera, const sr_3d_sprite_instance_t* sprites, sr_3d_prepare_sprites_args_t args);
```

- Placing: the position goes to view space and is projected. A sprite whose position is nearer
  than the near plane, or whose rect misses the scissor, is dropped. A scaled sprite's width in
  pixels is `size[0] * x_scale * half_width / -z`, and its height likewise with y. That is M3G's
  formula for a rigid model transform, without a transform for each sprite. An unscaled sprite's
  corner is rounded to a whole pixel, so its columns don't come and go as it moves (M3G stresses
  this for text labels). Every pixel takes the position's 1/z.
- Not lit and not fogged (sr_3d has no fog). No rotation within the screen, as M3G.
- Preparing: a call's sprites go into one segment of the list, each as a batch of two triangles
  covering its rect, filed under the bands its rows reach. Their scanline function samples the
  frame (1:1 or stepping U), skips the chroma key or a bitmap's clear bits, and tests and writes
  the one depth, clearing the z-buffer's segments it reaches as the mesh scanlines do. That loop
  is written in sr_3d after `sr_interpolate_scanline_UV_pixmap` and `sr_blit_line_noclip`, which
  are static in sr_backbuffer.h and can't take a depth test. Bands, threads, list order and
  recording come with the list.
- Into a display's backbuffer the call is queued with the meshes: `sr_3d_draw_mesh_queue_t`'s
  instances become a run of meshes or a run of sprites, so they are drawn in the order called and
  2D isn't drawn between them. The sprites are copied into the queue, grown and kept as its
  instances are; the sheets, images and z-buffer must stay as they are until the frame is
  presented.
- Allocation: nothing a frame beyond the list and queue growing, as for meshes.

## Not now

- A frame table for packed atlases, whose frames are trimmed and of different sizes. It would be a
  `frames` pointer on `sr_sprite_sheet_t`, NULL for the grid, so it adds without a change.
- An alpha factor (`sr_3d_material_t::alpha` is reserved) and picking.
- A chroma key on textured materials (fences, foliage on meshes) is a separate issue: it costs a
  compare in the mesh scanline variants and needs timing on the ESP32.

## Done when

- `sr_draw_sprite` and the 3D sprites are in, with Doxygen and a CHANGELOG line.
- A test app scene: a keyed forest on a floor and an animated explosion, and a 2D sheet animating.
- `check.cpp` hashes it, with `bands1`, `3` and `8` matching, and `regression.sh` is otherwise
  unchanged.
- A perf test on the ESP32: unscaled and scaled sprites against a textured quad of the same size.
