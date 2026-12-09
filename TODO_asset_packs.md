# Asset packs

Issue 362. Textures, sprite sheets, sprites, materials, meshes and their clips exported from Unity
to one file, a pack, which an app maps (`platform_file_open`) and reads in place by id.

## API: `lib/sr_assets/sr_assets.h`

```c
typedef struct sr_assets_t sr_assets_t;    // opaque
typedef enum
{
    SR_ASSETS_TYPE_TEXTURE,     // sr_backbuffer_t: a pixmap or a bitmap
    SR_ASSETS_TYPE_SHEET,       // sr_sprite_sheet_t
    SR_ASSETS_TYPE_SPRITE,      // sr_3d_sprite_t
    SR_ASSETS_TYPE_MATERIAL,    // sr_3d_material_t
    SR_ASSETS_TYPE_MESH,        // sr_3d_mesh_t
    SR_ASSETS_TYPE_CLIP         // sr_3d_animation_clip_t, named "<mesh>/<clip>"
} sr_assets_type_t;            // stored in packs: values are only ever added

sr_assets_t* sr_assets_load(const void* data, uint32_t size, sr_allocator_t allocator);
void sr_assets_unload(sr_assets_t* assets);
const void* sr_assets_get(const sr_assets_t* assets, sr_assets_type_t type, uint32_t id);
uint32_t sr_assets_hash(const char* name);
```

- An id is the 32-bit FNV-1a hash of the asset's name. The exporter writes `<pack>_assets.h`,
  `#define FOREST_MESH_FENCE 0x...u` for each, and fails when two names of one type collide.
  `sr_assets_hash` gives the same at run time, so the header is optional.
- `sr_assets_get` returns the library's own structs, or NULL for an id the pack lacks or a
  type this build doesn't know. A lookup is a binary search of the type's sorted hashes.
- `sr_assets_load` makes one allocation holding every struct (and, off the boards, the converted
  pixels). Every pointer stays valid, and the pack's bytes must, until `sr_assets_unload`.
  Arrays (positions, strips, key frames, pixels) are read in place.

```c
// app_init
platform_file_open(PLATFORM_FILES_RESOURCES, "forest.srpack", allocator, &forest_file);
forest = sr_assets_load(forest_file.data, forest_file.size, allocator);
pieces[PIECE_FENCE] = (const sr_3d_mesh_t*)sr_assets_get(forest, SR_ASSETS_TYPE_MESH, FOREST_MESH_FENCE);
// app_cleanup
sr_assets_unload(forest);
platform_file_close(&forest_file);
```

## Format, version 1

Little-endian. Offsets are from the pack's start; 0 means none (the header is there). Every
array starts on a 16-byte boundary.

```
header     "SRPK"  u16 version  u16 SR_FIXED_SHIFT  u32 size  u32 sections_count  u32 sections_offset
section    u16 type  u16 record_size  u32 count  u32 records_offset  u32 ids_count  u32 ids_offset
ids        { u32 hash, u32 index } sorted by hash: only named records
```

`record_size` lets a later version grow a record: a loader reads the fields it knows. A loader
skips sections of types it doesn't know. Records refer to each other by index in their section.

- texture: width, height, kind (pixmap, bitmap, bitmap MSB), pitch, transparent, pixels.
  Pixmaps are `SR_PIXEL_RGB565_SWAPPED`, every board's format, read in place; other builds
  convert once at load, widening 5 and 6 bits to 8 by repeating their top bits.
- sheet: texture index and `sr_sprite_sheet_t`'s frame layout.
- sprite: sheet index, size, anchor, compositing, colour (RGB565 swapped, converted as pixels).
- material: `sr_3d_material_t`'s values, texture index or none.
- mesh: its arrays, its submeshes (an array of records: strips, lengths, triangle colours,
  material index), its skin, and its clips as a range of the clip section.
- clip: frame times, frames per second, first frame, count, loops.

The loader checks the header, that every array lies inside the pack and is aligned, and every
index the draw calls follow (strip indices, colour indices, bones, references): a pack that fails
loads as NULL.

## Decided against: layout-matched loading

The arrays are read in place, with no copy (positions, normals, strips, colours, skins, key
frames, clip times, and pixmaps on the boards). The structs that point to them are not: the
loader makes them from the records, about a hundred bytes a mesh, once. A pack whose bytes
are the structs themselves was decided against:

- The structs hold pointers, which a pack would need fixed up where it is mapped. Packs are
  read-only (flash on the boards, a read-only mapping on the desktops), so fixing up is a copy
  anyway.
- Pointers are 4 bytes on the ESP32 and 8 on the desktops, and padding is the compiler's: one
  pack couldn't be the structs of every build.
- Records of fixed fields, each section with its record size, let older builds read newer packs.
  The library's structs change with the library.
- Structs of offsets rather than pointers would make the pack the structs, but change
  `sr_3d_mesh_t` and the others for every caller, generated headers included, and add an
  offset to every array read, to save copying a few small structs at load.

## Writer: `sr_assets_write()`, with `SR_ASSETS_WRITER`

In `sr_assets.h`, built only where `SR_ASSETS_WRITER` is 1, so that apps that only load leave it
out. The format (`sr_assets_file_*_t`) is internal, in the implementation. It writes a pack from
the library's structs in memory: the demo's round-trip scenes, and `tools/assets/` turning the
generated headers into packs. Entries name assets; what a named asset points at and no entry
names (a submesh's material, a material's texture) is stored unnamed.

## Tests

`test_3d_assets` draws a textured cube, the teapot, a character posed by a clip, a mesh of two
submeshes whose materials share a texture with a sprite sheet, and sprites; once from the
structs, once from a pack the writer made of them. `check.c`'s `3d_assets_pack` must match
`3d_assets` in every configuration (its textures are exact in 565, for `pixel888`).

## Exporting

- `MeshExporter.cs`'s Assets > Export Asset Pack... writes the selected meshes, their clips,
  materials and textures (each once, by the Unity object it came from) and `<pack>_assets.h`:
  ids, and each mesh's clip and bone indices (`<PREFIX>_CLIP_INDEX_*`, `<PREFIX>_BONE_*`).
- `tools/assets/make_pack.py` makes a pack of generated headers, hand edits kept; Ruin Dash's
  pack is made so. `--compare` checks a pack against headers.

## Later

- Sprites from Unity: Unity's texture rows run bottom to top, as the meshes' textures are
  stored (v = 0 is the bottom row), but a sprite sheet's row 0 is its top. A texture shared by a
  material and a sprite needs one order for both: flip v in the meshes or the rows for sprites.
- A scene: instances of assets with model transforms, as a new section.
