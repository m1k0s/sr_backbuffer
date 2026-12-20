// SPDX-License-Identifier: Zlib
// Copyright (c) 2026 Michael Steliaros. The licence is at the end of this file.

#ifndef SR_ASSETS_H_
#define SR_ASSETS_H_

#include "sr_3d.h"
#include <stddef.h>
#include <stdint.h>

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *  @file sr_assets.h
 *  Asset packs: textures, sprite sheets, sprites, materials, meshes, their animation clips and
 *  fonts in one file, read in place, in a single header.
 *
 *  - **Loading:** sr_assets_load() takes a pack's bytes, typically a file mapped by the platform,
 *    and makes the library's own structs for everything in it (sr_backbuffer_t, sr_sprite_sheet_t,
 *    sr_3d_sprite_t, sr_3d_material_t, sr_3d_mesh_t, sr_3d_animation_clip_t, sr_font_t) in one
 *    allocation. Their arrays (positions, strips, key frames, pixels, glyphs) stay in the pack and
 *    are read in place.
 *  - **Finding:** sr_assets_get() gives an asset by type and id. An id is a hash of the asset's
 *    name (sr_assets_hash()), so it can be a constant the exporter generates or a name hashed as
 *    the program runs.
 *  - **Sharing:** assets in a pack refer to each other, so submeshes share materials, and
 *    materials, sprite sheets and fonts share textures.
 *  - **Writing:** sr_assets_write() makes a pack from the library's structs, in builds with
 *    SR_ASSETS_WRITER: tools and tests. mesh_3d_unity_exporter writes packs from Unity. The
 *    format is internal: this file's implementation describes it.
 *
 *  Pixmaps are stored as SR_PIXEL_RGB565_SWAPPED, every board's panel format, and read in
 *  place in builds of that format, alpha pixmaps (sr_backbuffer_type_alpha) included. Other
 *  builds convert them once, as the pack loads.
 *
 *  It needs sr_backbuffer.h and sr_3d.h. Define SR_ASSETS_IMPLEMENTATION before including it in
 *  exactly one file. A pack's life:
 *  @code
 *  platform_file_t file;
 *  platform_file_open(PLATFORM_FILES_RESOURCES, "forest.srpack", allocator, &file);
 *  sr_assets_t* forest = sr_assets_load(file.data, file.size, allocator);
 *  const sr_3d_mesh_t* fence = (const sr_3d_mesh_t*)sr_assets_get(forest, SR_ASSETS_TYPE_MESH, FOREST_MESH_FENCE);
 *  // ... draw fence each frame ...
 *  sr_assets_unload(forest);
 *  platform_file_close(&file);
 *  @endcode
 */

/**
 *  1 to build sr_assets_write() and declare sr_assets_entry_t, for tools and tests that write
 *  packs; 0, the default, leaves them out. Set it the same in every file that includes this one.
 */
#ifndef SR_ASSETS_WRITER
#define SR_ASSETS_WRITER 0
#endif

/**
 *  What an asset is, and so which struct sr_assets_get() returns for it. Packs store these
 *  values, so new types are only ever added.
 */
typedef enum
{
    SR_ASSETS_TYPE_TEXTURE = 0,     ///< An image: a pixmap or a bitmap (sr_backbuffer_t).
    SR_ASSETS_TYPE_SHEET = 1,       ///< A sprite sheet (sr_sprite_sheet_t).
    SR_ASSETS_TYPE_SPRITE = 2,      ///< A 3D sprite (sr_3d_sprite_t).
    SR_ASSETS_TYPE_MATERIAL = 3,    ///< A material (sr_3d_material_t).
    SR_ASSETS_TYPE_MESH = 4,        ///< A mesh (sr_3d_mesh_t), with its submeshes, skin and clips.
    SR_ASSETS_TYPE_CLIP = 5,        ///< An animation clip of a mesh (sr_3d_animation_clip_t), named "<mesh>/<clip>".
    SR_ASSETS_TYPE_FONT = 6         ///< A font (sr_font_t): its glyphs, and a pixmap or bitmap font's image a texture.
} sr_assets_type_t;

/** A loaded pack: see sr_assets_load(). Its fields are internal. */
typedef struct sr_assets_t sr_assets_t;

/**
 *  Loads a pack: checks it, and makes a struct for each asset in it, in one block from the
 *  allocator. The structs point into the pack's bytes, which must stay valid and unchanged until
 *  sr_assets_unload(). So must the structs' pointers: an asset is the same struct, at the same
 *  address, for as long as the pack is loaded.
 *
 *  A pack that is damaged, that a newer exporter wrote in a version this build can't read, or
 *  whose fixed point isn't this build's (SR_FIXED_SHIFT) doesn't load. Neither does one that
 *  refers to anything outside itself: every array, index and reference is checked, so a pack
 *  that loads can't make drawing read out of bounds. Types this build doesn't know are skipped.
 *  @param data         the pack's bytes, 4-byte aligned, as a mapped file and a block from an
 *                      allocator are.
 *  @param size         how many bytes it has.
 *  @param allocator    the allocator the block comes from.
 *  @return the pack, or NULL if it doesn't load or the block can't be allocated.
 */
sr_assets_t* sr_assets_load(const void* data, uint32_t size, sr_allocator_t allocator);

/**
 *  Unloads a pack: frees its block, after which none of its assets can be used. The caller then
 *  frees or closes the pack's bytes.
 *  @param assets   the pack, or NULL to do nothing.
 */
void sr_assets_unload(sr_assets_t* assets);

/**
 *  Finds an asset in a loaded pack. Look assets up once, as the pack loads, and keep the
 *  pointers: a lookup is a binary search of the type's ids.
 *  @code
 *  const sr_3d_mesh_t* fence = (const sr_3d_mesh_t*)sr_assets_get(forest, SR_ASSETS_TYPE_MESH, FOREST_MESH_FENCE);
 *  const sr_3d_animation_clip_t* walk = (const sr_3d_animation_clip_t*)sr_assets_get(forest, SR_ASSETS_TYPE_CLIP,
 *      sr_assets_hash("character/walk"));
 *  @endcode
 *  @param assets   the pack.
 *  @param type     what the asset is: the struct returned is the one its sr_assets_type_t names.
 *  @param id       its id: sr_assets_hash() of its name.
 *  @return the asset, valid until sr_assets_unload(); NULL if the pack has no asset of that
 *          type and id, or this build doesn't know the type.
 */
const void* sr_assets_get(const sr_assets_t* assets, sr_assets_type_t type, uint32_t id);

/**
 *  An asset's id: the 32-bit FNV-1a hash of its name. The exporter writes the same values as
 *  constants, and refuses names of one type whose ids are the same.
 *  @param name the name, nul terminated: its bytes, so UTF-8 names hash as written.
 *  @return the id.
 */
uint32_t sr_assets_hash(const char* name);

// SR_DOCS: backbuffer.dox documents the writer, leaving SR_ASSETS_WRITER undefined so that it
// documents the switch too.
#if SR_ASSETS_WRITER || defined(SR_DOCS)

/** An asset to write, and its name. */
typedef struct
{
    sr_assets_type_t type;  ///< What it is, which says what asset points to.
    const char* name;       ///< Its name, whose sr_assets_hash() is its id. A clip's is "<mesh>/<clip>" by convention.
    const void* asset;      ///< The struct: an sr_backbuffer_t for SR_ASSETS_TYPE_TEXTURE, and so on.
} sr_assets_entry_t;

/**
 *  Writes a pack of assets. What they point to goes in too, once however many point to it: a
 *  mesh's submeshes, their materials and the materials' textures, a mesh's skin and clips, a
 *  sprite's sheet and its image, a font's glyphs and its image. What no entry names is unnamed in the pack, reached only
 *  through what points to it. A clip entry names one of a written mesh's clips, or is a clip of
 *  its own. Pixmaps are converted to SR_PIXEL_RGB565_SWAPPED, an alpha pixmap's colours too and its
 *  alpha kept: in an SR_PIXEL_XRGB8888 build, each colour channel loses its low bits.
 *  @param entries      the assets, each of its type and name once. Layers are from -63 to 63.
 *  @param count        how many there are.
 *  @param allocator    the allocator the pack comes from, and the memory used while writing.
 *  @param[out] pack    the pack, which the caller frees through the allocator; NULL on failure.
 *  @param[out] size    its size in bytes; 0 on failure.
 *  @return false if two entries of a type have the same id, or memory runs out.
 */
bool sr_assets_write(const sr_assets_entry_t* entries, uint32_t count, sr_allocator_t allocator, void** pack, uint32_t* size);

#endif // SR_ASSETS_WRITER

#ifdef  __cplusplus
}
#endif

#endif // SR_ASSETS_H_

// Compiled once in the file that defines SR_ASSETS_IMPLEMENTATION, however many of its
// includes reach this header.
#if defined(SR_ASSETS_IMPLEMENTATION) && !defined(SR_ASSETS_IMPLEMENTED_)
#define SR_ASSETS_IMPLEMENTED_

#include <string.h>

// The pack format's version this build reads and sr_assets_write() writes. A change that older
// loaders can't read raises it; a new type, or fields at a record's end, doesn't.
#define SR_ASSETS_FORMAT_VERSION 4

// sr_assets_file_header_t::magic: "SRPK".
#define SR_ASSETS_MAGIC "SRPK"

// An index in a record that refers to nothing, such as a material without a texture.
#define SR_ASSETS_NONE 0xffffffffu

// sr_assets_file_texture_t::kind: a pixmap of SR_PIXEL_RGB565_SWAPPED pixels, each two bytes,
// the 565 value's high byte first.
#define SR_ASSETS_TEXTURE_PIXMAP 0
// sr_assets_file_texture_t::kind: a bitmap, bit 0 leftmost, rows padded to whole bytes.
#define SR_ASSETS_TEXTURE_BITMAP 1
// sr_assets_file_texture_t::kind: a bitmap in Adafruit GFX's layout (sr_backbuffer_type_bitmap_msb).
#define SR_ASSETS_TEXTURE_BITMAP_MSB 2
// sr_assets_file_texture_t::kind: an alpha pixmap (sr_backbuffer_type_alpha), each texel four
// bytes: its premultiplied colour as SR_PIXEL_RGB565_SWAPPED's two, then its alpha, then 0. Read
// as a little-endian uint32_t, that is SR_PIXEL_RGB565_SWAPPED's sr_alpha_texel_t.
#define SR_ASSETS_TEXTURE_ALPHA 3

// sr_assets_file_texture_t::flags: a keyed pixmap (sr_backbuffer_type_keyed). Without it, a pixmap
// is opaque.
#define SR_ASSETS_TEXTURE_KEYED 1u

// A pack's header, at its start. A pack is a header, a directory of sections, one a type, and
// the arrays they point to:
//
// header | sections | texture records | ... | ids | ... | positions | strips | pixels | ...
//
// Every number is little-endian. Every offset is in bytes from the pack's start, and 0 means
// none. Arrays start on 16-byte boundaries. Records refer to each other by index in their
// section, or SR_ASSETS_NONE.
typedef struct
{
    char magic[4];              // SR_ASSETS_MAGIC, without its 0.
    uint16_t version;           // SR_ASSETS_FORMAT_VERSION.
    uint16_t fixed_shift;       // The SR_FIXED_SHIFT of its fixed-point values: a build of another doesn't load it.
    uint32_t size;              // The pack's size in bytes.
    uint32_t sections_count;    // How many sections there are.
    uint32_t sections_offset;   // Where the sections are (sr_assets_file_section_t).
    uint32_t reserved[3];       // 0.
} sr_assets_file_header_t;

// A section: every asset of one type. At most one a type.
typedef struct
{
    uint16_t type;              // Its type: an sr_assets_type_t.
    uint16_t record_size;       // Each record's size in bytes, a multiple of 4: at least its struct's, so that later versions can add fields at the end.
    uint32_t count;             // How many records there are.
    uint32_t records_offset;    // Where the records are.
    uint32_t ids_count;         // How many ids there are: one a named record. An unnamed record, such as a material only a mesh uses, is reached only through what refers to it.
    uint32_t ids_offset;        // Where the ids are (sr_assets_file_id_t), in increasing order of hash, each hash once.
} sr_assets_file_section_t;

// An asset's id and its record.
typedef struct
{
    uint32_t hash;              // sr_assets_hash() of its name.
    uint32_t index;             // Its record in the section.
} sr_assets_file_id_t;

// A texture: an sr_backbuffer_t of the pack's pixels.
typedef struct
{
    uint16_t width;             // Its width in pixels, at least 1.
    uint16_t height;            // Its height in pixels, at least 1.
    uint16_t pitch;             // How far apart rows are: in bytes, at least width * 2 for a pixmap, width * 4 for an alpha pixmap and (width + 7) / 8 for a bitmap; in bits for SR_ASSETS_TEXTURE_BITMAP_MSB, at least width.
    uint8_t kind;               // SR_ASSETS_TEXTURE_PIXMAP, SR_ASSETS_TEXTURE_ALPHA, SR_ASSETS_TEXTURE_BITMAP or SR_ASSETS_TEXTURE_BITMAP_MSB.
    uint8_t flags;              // SR_ASSETS_TEXTURE_KEYED for a keyed SR_ASSETS_TEXTURE_PIXMAP, or 0.
    uint16_t key;               // A keyed pixmap's chroma key, as a 565 value: red in the top 5 bits.
    uint16_t reserved1;         // 0.
    uint32_t pixels_offset;     // Where its pixels are: pitch * height bytes, or (pitch * height + 7) / 8 for SR_ASSETS_TEXTURE_BITMAP_MSB.
} sr_assets_file_texture_t;

// A sprite sheet: sr_sprite_sheet_t, its image a texture.
typedef struct
{
    uint32_t texture;           // Its texture's index.
    int16_t x;                  // sr_sprite_sheet_t::x.
    int16_t y;                  // sr_sprite_sheet_t::y.
    int16_t w;                  // sr_sprite_sheet_t::w.
    int16_t h;                  // sr_sprite_sheet_t::h.
    int16_t stride_x;           // sr_sprite_sheet_t::stride_x.
    int16_t stride_y;           // sr_sprite_sheet_t::stride_y.
    uint16_t columns;           // sr_sprite_sheet_t::columns.
    uint16_t count;             // sr_sprite_sheet_t::count.
} sr_assets_file_sheet_t;

// A 3D sprite: sr_3d_sprite_t, its sheet a sheet's index.
typedef struct
{
    uint32_t sheet;             // Its sheet's index.
    int32_t size[2];            // sr_3d_sprite_t::size.
    uint8_t anchor;             // sr_3d_sprite_t::anchor.
    uint8_t compositing;        // sr_3d_sprite_t::compositing.
    uint16_t color;             // sr_3d_sprite_t::color, as a 565 value.
    int8_t layer;               // sr_3d_sprite_t::layer. Older packs' records end before it (SR_ASSETS_SPRITE_SIZE_NO_LAYER).
    uint8_t reserved[3];        // 0.
} sr_assets_file_sprite_t;

// The size of a sprite's record in packs from before it had a layer.
#define SR_ASSETS_SPRITE_SIZE_NO_LAYER 16

// A material: sr_3d_material_t, its diffuse map a texture's index.
typedef struct
{
    int32_t ambient[3];             // sr_3d_material_t::ambient: red, green and blue.
    int32_t diffuse[3];             // sr_3d_material_t::diffuse.
    int32_t specular[3];            // sr_3d_material_t::specular.
    int32_t shininess;              // sr_3d_material_t::shininess.
    int32_t transparency;           // sr_3d_material_t::transparency.
    int32_t depth_offset_factor;    // sr_3d_material_t::depth_offset_factor.
    int32_t depth_offset_units;     // sr_3d_material_t::depth_offset_units.
    uint32_t texture;               // Its diffuse map's index, or SR_ASSETS_NONE.
    uint8_t compositing;            // sr_3d_material_t::compositing.
    uint8_t texture_blend;          // sr_3d_material_t::texture_blend.
    uint8_t texture_wrap;           // sr_3d_material_t::texture_wrap.
    uint8_t shading;                // sr_3d_material_t::shading.
    uint8_t culling;                // sr_3d_material_t::culling.
    uint8_t perspective;            // sr_3d_material_t::perspective.
    int8_t layer;                   // sr_3d_material_t::layer. 0 in older packs, where it was reserved.
    uint8_t reserved;               // 0.
} sr_assets_file_material_t;

// A submesh: sr_3d_submesh_t, in an array its mesh points to.
typedef struct
{
    uint32_t strips_offset;             // sr_3d_submesh_t::strips: strips_count uint16_t.
    uint16_t strips_count;              // sr_3d_submesh_t::strips_count.
    uint16_t strip_lengths_count;       // sr_3d_submesh_t::strip_lengths_count.
    uint32_t strip_lengths_offset;      // sr_3d_submesh_t::strip_lengths: strip_lengths_count uint16_t.
    uint32_t triangle_colors_offset;    // sr_3d_submesh_t::triangle_colors, or 0: strips_count - 2 * strip_lengths_count bytes.
    uint32_t material;                  // Its material's index, or SR_ASSETS_NONE to skip the submesh.
} sr_assets_file_submesh_t;

// A mesh: sr_3d_mesh_t, with its submeshes, its skin and a range of the clips.
typedef struct
{
    uint32_t positions_offset;          // sr_3d_mesh_t::positions: vertices_count * 3 int16_t.
    uint16_t vertices_count;            // sr_3d_mesh_t::vertices_count.
    int8_t positions_range_log2;        // sr_3d_mesh_t::positions_range_log2.
    uint8_t reserved0;                  // 0.
    int32_t positions_center[3];        // sr_3d_mesh_t::positions_center.
    int32_t positions_extents[3];       // sr_3d_mesh_t::positions_extents.
    uint32_t normals_offset;            // sr_3d_mesh_t::normals, or 0: vertices_count * 3 int8_t.
    uint32_t texcoords0_offset;         // sr_3d_mesh_t::texcoords0, or 0: vertices_count * 2 uint16_t.
    int32_t texcoords0_scale;           // sr_3d_mesh_t::texcoords0_scale.
    uint32_t colors_offset;             // sr_3d_mesh_t::colors, or 0: colors_count * 4 bytes.
    uint16_t colors_count;              // sr_3d_mesh_t::colors_count, at most 256.
    uint16_t submeshes_count;           // sr_3d_mesh_t::submeshes_count, at most SR_3D_MESH_MAX_SUBMESHES.
    uint32_t vertex_colors_offset;      // sr_3d_mesh_t::vertex_colors, or 0: vertices_count bytes.
    uint8_t color[4];                   // sr_3d_mesh_t::color.
    uint32_t submeshes_offset;          // Its submeshes (sr_assets_file_submesh_t), submeshes_count of them.
    uint32_t skin_vertices_offset;      // sr_3d_skin_t::vertices, 3 bytes each (sr_3d_skin_vertex_t), vertices_count of them; or 0 for no skin.
    uint32_t skin_frames_offset;        // sr_3d_skin_t::frames: skin_frames_count * skin_bones_count * SR_3D_SKIN_BONE_SIZE int16_t.
    uint16_t skin_rigid_count;          // sr_3d_skin_t::rigid_count.
    uint16_t skin_frames_count;         // sr_3d_skin_t::frames_count.
    uint8_t skin_bones_count;           // sr_3d_skin_t::bones_count.
    uint8_t reserved1[3];               // 0.
    uint32_t first_clip;                // sr_3d_mesh_t::clips: its first clip's index in the clips' section.
    uint16_t clips_count;               // sr_3d_mesh_t::clips_count: they follow one another from first_clip.
    uint16_t reserved2;                 // 0.
} sr_assets_file_mesh_t;

// An animation clip: sr_3d_animation_clip_t.
typedef struct
{
    uint32_t frame_times_offset;    // sr_3d_animation_clip_t::frame_times, or 0: frames_count int32_t, plus one if it loops.
    int32_t frames_per_second;      // sr_3d_animation_clip_t::frames_per_second.
    uint16_t first_frame;           // sr_3d_animation_clip_t::first_frame.
    uint16_t frames_count;          // sr_3d_animation_clip_t::frames_count.
    uint8_t loops;                  // sr_3d_animation_clip_t::loops: 0 or 1.
    uint8_t reserved[3];            // 0.
} sr_assets_file_clip_t;

// A font: sr_font_t. Its glyphs are sr_glyph_t, read in place: seven 16-bit fields, as the
// struct lays them out (checked below), so a change to sr_glyph_t is a new version.
typedef struct
{
    uint32_t glyphs_offset;     // sr_font_t::glyphs: last - first + 1 sr_glyph_t.
    uint32_t texture;           // sr_font_pixmap and sr_font_bitmap: its image's texture index, a pixmap or an SR_ASSETS_TEXTURE_BITMAP. SR_ASSETS_NONE otherwise.
    uint32_t bits_offset;       // sr_font_concat_bitmaps: sr_font_t::data, bits_size bytes. 0 otherwise.
    uint32_t bits_size;         // How many bytes of bits there are.
    uint16_t first;             // sr_font_t::first, at most ' '.
    uint16_t last;              // sr_font_t::last, from ' ' to 255.
    uint16_t y_advance;         // sr_font_t::y_advance.
    uint16_t baseline;          // sr_font_t::baseline.
    uint8_t format;             // sr_font_t::format: an sr_font_data_format_t.
    uint8_t reserved[3];        // 0.
} sr_assets_file_font_t;


// The records' sizes are the format's: a change to one is a new version, but for fields added at its
// end, which the loader reads only from sections whose records have them.
typedef char sr_assets_check_header_[sizeof(sr_assets_file_header_t) == 32 ? 1 : -1];
typedef char sr_assets_check_section_[sizeof(sr_assets_file_section_t) == 20 ? 1 : -1];
typedef char sr_assets_check_texture_[sizeof(sr_assets_file_texture_t) == 16 ? 1 : -1];
typedef char sr_assets_check_sheet_[sizeof(sr_assets_file_sheet_t) == 20 ? 1 : -1];
typedef char sr_assets_check_sprite_[sizeof(sr_assets_file_sprite_t) == 20 && offsetof(sr_assets_file_sprite_t, layer) == SR_ASSETS_SPRITE_SIZE_NO_LAYER ? 1 : -1];
typedef char sr_assets_check_material_[sizeof(sr_assets_file_material_t) == 64 ? 1 : -1];
typedef char sr_assets_check_submesh_[sizeof(sr_assets_file_submesh_t) == 20 ? 1 : -1];
typedef char sr_assets_check_mesh_[sizeof(sr_assets_file_mesh_t) == 88 ? 1 : -1];
typedef char sr_assets_check_clip_[sizeof(sr_assets_file_clip_t) == 16 ? 1 : -1];
typedef char sr_assets_check_font_[sizeof(sr_assets_file_font_t) == 28 ? 1 : -1];
// A font's glyphs are read in place: sr_glyph_t's fields, 2 bytes each, in the order they're stored.
typedef char sr_assets_check_glyph_[sizeof(sr_glyph_t) == 14 && offsetof(sr_glyph_t, x) == 0 && offsetof(sr_glyph_t, y) == 2 &&
    offsetof(sr_glyph_t, width) == 4 && offsetof(sr_glyph_t, height) == 6 && offsetof(sr_glyph_t, x_advance) == 8 &&
    offsetof(sr_glyph_t, x_offset) == 10 && offsetof(sr_glyph_t, y_offset) == 12 ? 1 : -1];
// A skin's vertices are read in place, 3 bytes each.
typedef char sr_assets_check_skin_vertex_[sizeof(sr_3d_skin_vertex_t) == 3 ? 1 : -1];

// The types this build knows: SR_ASSETS_TYPE_FONT is the last.
#define SR_ASSETS_TYPES 7

// A type's assets: its section's records and ids, and the structs made of them.
typedef struct
{
    const uint8_t* records;
    uint32_t record_size;
    uint32_t count;
    const sr_assets_file_id_t* ids;
    uint32_t ids_count;
    uint8_t* objects;               // count structs of object_size bytes.
    uint32_t object_size;
} sr_assets_section_t;

struct sr_assets_t
{
    sr_allocator_t allocator;
    sr_assets_section_t sections[SR_ASSETS_TYPES];
};

// The structs each type makes, in the order the block holds them.
static const uint32_t sr_assets_object_sizes[SR_ASSETS_TYPES] =
{
    sizeof(sr_backbuffer_t), sizeof(sr_sprite_sheet_t), sizeof(sr_3d_sprite_t),
    sizeof(sr_3d_material_t), sizeof(sr_3d_mesh_t), sizeof(sr_3d_animation_clip_t), sizeof(sr_font_t)
};

// The smallest record each type's section can have: the oldest packs'.
static const uint32_t sr_assets_smallest_record_sizes[SR_ASSETS_TYPES] =
{
    sizeof(sr_assets_file_texture_t), sizeof(sr_assets_file_sheet_t), SR_ASSETS_SPRITE_SIZE_NO_LAYER,
    sizeof(sr_assets_file_material_t), sizeof(sr_assets_file_mesh_t), sizeof(sr_assets_file_clip_t), sizeof(sr_assets_file_font_t)
};

uint32_t sr_assets_hash(const char* name)
{
    assert(name != NULL);
    uint32_t hash = 0x811c9dc5u;
    for (const uint8_t* p = (const uint8_t*)name; *p != 0; ++p)
    {
        hash = (hash ^ *p) * 0x01000193u;
    }
    return hash;
}

// A 565 value as this build's pixel: each channel widened to 8 bits by repeating its top bits,
// so that 565 white is white in XRGB8888, then packed. In RGB565 builds that gives the value
// back; in SR_PIXEL_RGB565_SWAPPED ones, its bytes swapped, as the pack's pixels are in memory.
static sr_pixel_t sr_assets_pixel(uint32_t value)
{
    const uint32_t r = (value >> 11) & 0x1f;
    const uint32_t g = (value >> 5) & 0x3f;
    const uint32_t b = value & 0x1f;
    return sr_pack_pixel((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2));
}

// The pack being loaded: its bytes and size.
typedef struct
{
    const uint8_t* data;
    uint32_t size;
} sr_assets_pack_t;

// Whether an array of count elements of element_size bytes at offset lies in the pack, and is
// aligned for them: sets *array to it, or to NULL for offset 0, which only count 0 may have
// unless optional.
static bool sr_assets_array(const sr_assets_pack_t* pack, uint32_t offset, uint64_t count, uint32_t element_size, uint32_t alignment, bool optional, const void** array)
{
    *array = NULL;
    if (offset == 0) { return optional || count == 0; }
    const uint64_t bytes = count * element_size;
    if ((offset & (alignment - 1u)) != 0 || (uint64_t)offset + bytes > pack->size) { return false; }
    *array = pack->data + offset;
    return true;
}

// The record index of a type's section, or NULL if index is out of range.
static const void* sr_assets_record(const sr_assets_section_t* section, uint32_t index)
{
    return index < section->count ? section->records + (size_t)index * section->record_size : NULL;
}

// Whether every index in an array of count bytes or uint16_t is under limit.
static bool sr_assets_indices_u8(const uint8_t* indices, uint32_t count, uint32_t limit)
{
    for (uint32_t i = 0; i < count; ++i) { if (indices[i] >= limit) { return false; } }
    return true;
}

static bool sr_assets_indices_u16(const uint16_t* indices, uint32_t count, uint32_t limit)
{
    for (uint32_t i = 0; i < count; ++i) { if (indices[i] >= limit) { return false; } }
    return true;
}

// The bytes a texture of a record converts into in builds other than SR_PIXEL_RGB565_SWAPPED's: a
// multiple of 4, so that every alpha pixmap's texels stay aligned.
static uint64_t sr_assets_converted_size(const sr_assets_file_texture_t* record)
{
    const uint64_t texels = (uint64_t)record->width * record->height;
    switch (record->kind)
    {
    case SR_ASSETS_TEXTURE_PIXMAP: return (texels * sizeof(sr_pixel_t) + 3u) & ~(uint64_t)3u;
    case SR_ASSETS_TEXTURE_ALPHA: return texels * sizeof(sr_alpha_texel_t);
    default: return 0;
    }
}

static bool sr_assets_load_texture(const sr_assets_pack_t* pack, const sr_assets_file_texture_t* record, sr_backbuffer_t* texture, uint8_t** converted)
{
    const uint32_t width = record->width;
    const uint32_t height = record->height;
    const uint32_t pitch = record->pitch;
    if (width == 0 || height == 0) { return false; }
    const void* pixels;
    sr_backbuffer_type_t type;
    switch (record->kind)
    {
    case SR_ASSETS_TEXTURE_PIXMAP:
        if (pitch < width * 2u || !sr_assets_array(pack, record->pixels_offset, (uint64_t)pitch * height, 1, 2, false, &pixels)) { return false; }
        type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external);
        if ((record->flags & SR_ASSETS_TEXTURE_KEYED) != 0) { type = (sr_backbuffer_type_t)(type | sr_backbuffer_type_keyed); }
        break;
    case SR_ASSETS_TEXTURE_ALPHA:
        if (pitch < width * 4u || (pitch & 3u) != 0 || record->flags != 0 ||
            !sr_assets_array(pack, record->pixels_offset, (uint64_t)pitch * height, 1, 4, false, &pixels))
        {
            return false;
        }
        type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external);
        break;
    case SR_ASSETS_TEXTURE_BITMAP:
        if (pitch < (width + 7u) / 8u || !sr_assets_array(pack, record->pixels_offset, (uint64_t)pitch * height, 1, 1, false, &pixels)) { return false; }
        type = (sr_backbuffer_type_t)(sr_backbuffer_type_bitmap | sr_backbuffer_type_external);
        break;
    case SR_ASSETS_TEXTURE_BITMAP_MSB:
        if (pitch < width || !sr_assets_array(pack, record->pixels_offset, ((uint64_t)pitch * height + 7u) / 8u, 1, 1, false, &pixels)) { return false; }
        type = (sr_backbuffer_type_t)(sr_backbuffer_type_bitmap | sr_backbuffer_type_bitmap_msb | sr_backbuffer_type_external);
        break;
    default:
        return false;
    }
    texture->buffer = (uint8_t*)pixels;
    texture->width = (uint16_t)width;
    texture->height = (uint16_t)height;
    texture->pitch = (uint16_t)pitch;
    texture->scissor_x1 = (int16_t)(width - 1u);
    texture->scissor_y1 = (int16_t)(height - 1u);
    texture->type = type;
    texture->key = sr_assets_pixel(record->key);
#if !defined(SR_PIXEL_RGB565_SWAPPED)
    // Other builds read their own pixels, converted into the block.
    if (record->kind == SR_ASSETS_TEXTURE_PIXMAP)
    {
        sr_pixel_t* out = (sr_pixel_t*)*converted;
        for (uint32_t y = 0; y < height; ++y)
        {
            const uint8_t* row = (const uint8_t*)pixels + (size_t)y * pitch;
            for (uint32_t x = 0; x < width; ++x)
            {
                out[y * width + x] = sr_assets_pixel(((uint32_t)row[x * 2u] << 8) | row[x * 2u + 1u]);
            }
        }
        texture->buffer = (uint8_t*)out;
        texture->pitch = (uint16_t)(width * sizeof(sr_pixel_t));
    }
    else if (record->kind == SR_ASSETS_TEXTURE_ALPHA)
    {
        // The colour converted as a pixmap's is, the alpha moved to where this build keeps it.
        sr_alpha_texel_t* out = (sr_alpha_texel_t*)(void*)*converted;
        for (uint32_t y = 0; y < height; ++y)
        {
            const uint8_t* row = (const uint8_t*)pixels + (size_t)y * pitch;
            for (uint32_t x = 0; x < width; ++x)
            {
                const uint8_t* texel = row + x * 4u;
                out[y * width + x] = (sr_alpha_texel_t)sr_assets_pixel(((uint32_t)texel[0] << 8) | texel[1]) |
                    (sr_alpha_texel_t)texel[2] << SR_ALPHA_TEXEL_SHIFT;
            }
        }
        texture->buffer = (uint8_t*)out;
        texture->pitch = (uint16_t)(width * sizeof(sr_alpha_texel_t));
    }
    *converted += sr_assets_converted_size(record);
#else
    SR_UNUSED(converted);
#endif
    return true;
}

// Whether every frame of a sheet lies inside its image, as drawing a sprite asserts.
static bool sr_assets_sheet_fits(const sr_sprite_sheet_t* sheet)
{
    const sr_backbuffer_t* image = sheet->image;
    if (sheet->w == 0) { return sheet->count <= 1; }
    if (sheet->x < 0 || sheet->y < 0 || sheet->w < 0 || sheet->h <= 0 || sheet->stride_x < 0 || sheet->stride_y < 0) { return false; }
    const int32_t count = sheet->count == 0 ? 1 : sheet->count;
    const int32_t columns = sheet->columns == 0 || sheet->columns > count ? count : sheet->columns;
    const int32_t rows = (count + columns - 1) / columns;
    const int32_t stride_x = sheet->stride_x == 0 ? sheet->w : sheet->stride_x;
    const int32_t stride_y = sheet->stride_y == 0 ? sheet->h : sheet->stride_y;
    return sheet->x + (columns - 1) * stride_x + sheet->w <= image->width &&
        sheet->y + (rows - 1) * stride_y + sheet->h <= image->height;
}

// Makes a font, its image one of the textures. Every glyph that draws must lie in its image, as
// sr_draw_text() reads it: a pixmap or bitmap glyph's rectangle in the texture, within the
// 16-bit scissor it is drawn through, or a concat bitmap glyph's bytes in the bits.
static bool sr_assets_load_font(const sr_assets_pack_t* pack, const sr_assets_t* assets, const sr_assets_file_font_t* record, sr_font_t* font)
{
    const uint32_t first = record->first;
    const uint32_t last = record->last;
    const void* glyphs;
    if (first > ' ' || last < ' ' || last > 255 ||
        !sr_assets_array(pack, record->glyphs_offset, last - first + 1u, sizeof(sr_glyph_t), 2, false, &glyphs))
    {
        return false;
    }
    const sr_assets_section_t* textures = &assets->sections[SR_ASSETS_TYPE_TEXTURE];
    const sr_backbuffer_t* image = NULL;
    const void* bits = NULL;
    switch (record->format)
    {
    case sr_font_pixmap:
    case sr_font_bitmap:
    {
        if (record->texture >= textures->count) { return false; }
        image = (const sr_backbuffer_t*)textures->objects + record->texture;
        const bool pixmap = (image->type & sr_backbuffer_type_pixmap) != 0 && (image->type & sr_backbuffer_type_alpha) == 0;
        const bool bitmap_lsb = (image->type & sr_backbuffer_type_bitmap) != 0 && (image->type & sr_backbuffer_type_bitmap_msb) == 0;
        if (record->format == sr_font_pixmap ? !pixmap : !bitmap_lsb) { return false; }
        break;
    }
    case sr_font_concat_bitmaps:
        if (!sr_assets_array(pack, record->bits_offset, record->bits_size, 1, 1, false, &bits) || bits == NULL) { return false; }
        break;
    default:
        return false;
    }
    const sr_glyph_t* glyph = (const sr_glyph_t*)glyphs;
    for (uint32_t i = 0; i <= last - first; ++i)
    {
        const uint32_t x = glyph[i].x;
        const uint32_t y = glyph[i].y;
        const uint32_t width = glyph[i].width;
        const uint32_t height = glyph[i].height;
        if (width == 0 || height == 0) { continue; }
        if (image != NULL)
        {
            if (x + width > image->width || y + height > image->height || x + width > (uint32_t)INT16_MAX + 1u || y + height > (uint32_t)INT16_MAX + 1u) { return false; }
        }
        else if (y != 0 || x + (width * height + 7u) / 8u > record->bits_size)
        {
            return false;
        }
    }
    *font = (sr_font_t){ .data = image != NULL ? (void*)image : (void*)bits, .glyphs = (sr_glyph_t*)glyph, .first = (uint16_t)first,
        .last = (uint16_t)last, .y_advance = record->y_advance, .baseline = record->baseline, .format = (sr_font_data_format_t)record->format };
    return true;
}

static bool sr_assets_load_submesh(const sr_assets_pack_t* pack, const sr_assets_t* assets, const sr_assets_file_submesh_t* record, const sr_3d_mesh_t* mesh, sr_3d_submesh_t* submesh)
{
    const void* strips;
    const void* lengths;
    const void* colors;
    if (!sr_assets_array(pack, record->strips_offset, record->strips_count, 2, 2, false, &strips) ||
        !sr_assets_array(pack, record->strip_lengths_offset, record->strip_lengths_count, 2, 2, false, &lengths) ||
        !sr_assets_indices_u16((const uint16_t*)strips, record->strips_count, mesh->vertices_count))
    {
        return false;
    }
    // Every strip makes a triangle at least, and the strips fill strips.
    uint32_t total = 0;
    for (uint32_t i = 0; i < record->strip_lengths_count; ++i)
    {
        const uint32_t length = ((const uint16_t*)lengths)[i];
        if (length < 3) { return false; }
        total += length;
    }
    if (total != record->strips_count) { return false; }
    const uint32_t triangles = total - 2u * record->strip_lengths_count;
    if (!sr_assets_array(pack, record->triangle_colors_offset, triangles, 1, 1, true, &colors) ||
        (colors != NULL && !sr_assets_indices_u8((const uint8_t*)colors, triangles, mesh->colors_count)))
    {
        return false;
    }
    const sr_assets_section_t* materials = &assets->sections[SR_ASSETS_TYPE_MATERIAL];
    if (record->material != SR_ASSETS_NONE && record->material >= materials->count) { return false; }
    submesh->strips = (const uint16_t*)strips;
    submesh->strips_count = record->strips_count;
    submesh->strip_lengths = (const uint16_t*)lengths;
    submesh->strip_lengths_count = record->strip_lengths_count;
    submesh->triangle_colors = (const uint8_t*)colors;
    submesh->material = record->material == SR_ASSETS_NONE ? NULL : (const sr_3d_material_t*)(materials->objects + (size_t)record->material * materials->object_size);
    return true;
}

static bool sr_assets_load_mesh(const sr_assets_pack_t* pack, const sr_assets_t* assets, const sr_assets_file_mesh_t* record, sr_3d_mesh_t* mesh, sr_3d_submesh_t** submeshes, sr_3d_skin_t** skins)
{
    const uint32_t vertices = record->vertices_count;
    const void* positions;
    const void* normals;
    const void* texcoords;
    const void* colors;
    const void* vertex_colors;
    const void* submesh_records;
    if (record->positions_range_log2 < -16 || record->positions_range_log2 > 15 || record->colors_count > 256 ||
        record->submeshes_count > SR_3D_MESH_MAX_SUBMESHES ||
        !sr_assets_array(pack, record->positions_offset, vertices * 3u, 2, 2, false, &positions) ||
        !sr_assets_array(pack, record->normals_offset, vertices * 3u, 1, 1, true, &normals) ||
        !sr_assets_array(pack, record->texcoords0_offset, vertices * 2u, 2, 2, true, &texcoords) ||
        !sr_assets_array(pack, record->colors_offset, record->colors_count * 4u, 1, 1, true, &colors) ||
        !sr_assets_array(pack, record->vertex_colors_offset, vertices, 1, 1, true, &vertex_colors) ||
        !sr_assets_array(pack, record->submeshes_offset, record->submeshes_count, sizeof(sr_assets_file_submesh_t), 4, false, &submesh_records))
    {
        return false;
    }
    const uint32_t colors_count = colors == NULL ? 0 : record->colors_count;
    if (vertex_colors != NULL && !sr_assets_indices_u8((const uint8_t*)vertex_colors, vertices, colors_count)) { return false; }
    mesh->positions = (const int16_t*)positions;
    mesh->vertices_count = (uint16_t)vertices;
    mesh->positions_range_log2 = record->positions_range_log2;
    for (uint32_t i = 0; i < 3; ++i)
    {
        mesh->positions_center[i] = record->positions_center[i];
        mesh->positions_extents[i] = record->positions_extents[i];
    }
    mesh->normals = (const int8_t*)normals;
    mesh->texcoords0 = (const uint16_t*)texcoords;
    mesh->texcoords0_scale = record->texcoords0_scale;
    mesh->colors = (const uint8_t*)colors;
    mesh->colors_count = (uint16_t)colors_count;
    mesh->vertex_colors = (const uint8_t*)vertex_colors;
    memcpy(mesh->color, record->color, sizeof(mesh->color));

    sr_3d_submesh_t* submesh = *submeshes;
    for (uint32_t i = 0; i < record->submeshes_count; ++i)
    {
        if (!sr_assets_load_submesh(pack, assets, (const sr_assets_file_submesh_t*)submesh_records + i, mesh, &submesh[i])) { return false; }
    }
    mesh->submeshes = submesh;
    mesh->submeshes_count = record->submeshes_count;
    *submeshes = submesh + record->submeshes_count;

    if (record->skin_vertices_offset != 0)
    {
        const uint32_t bones = record->skin_bones_count;
        const void* skin_vertices;
        const void* frames;
        if (bones == 0 || record->skin_frames_count == 0 || record->skin_rigid_count > vertices ||
            !sr_assets_array(pack, record->skin_vertices_offset, vertices, sizeof(sr_3d_skin_vertex_t), 1, false, &skin_vertices) ||
            !sr_assets_array(pack, record->skin_frames_offset, (uint64_t)record->skin_frames_count * bones * SR_3D_SKIN_BONE_SIZE, 2, 2, false, &frames))
        {
            return false;
        }
        const sr_3d_skin_vertex_t* skin_vertex = (const sr_3d_skin_vertex_t*)skin_vertices;
        for (uint32_t i = 0; i < vertices; ++i)
        {
            if (skin_vertex[i].bones[0] >= bones || (i >= record->skin_rigid_count && skin_vertex[i].weight != 0 && skin_vertex[i].bones[1] >= bones)) { return false; }
        }
        sr_3d_skin_t* skin = (*skins)++;
        skin->vertices = skin_vertex;
        skin->rigid_count = record->skin_rigid_count;
        skin->frames = (const int16_t*)frames;
        skin->frames_count = record->skin_frames_count;
        skin->bones_count = (uint8_t)bones;
        mesh->skin = skin;
    }

    // Its clips, which play its skin's key frames.
    const sr_assets_section_t* clips = &assets->sections[SR_ASSETS_TYPE_CLIP];
    if (record->clips_count != 0)
    {
        if ((uint64_t)record->first_clip + record->clips_count > clips->count) { return false; }
        const sr_3d_animation_clip_t* clip = (const sr_3d_animation_clip_t*)(clips->objects + (size_t)record->first_clip * clips->object_size);
        for (uint32_t i = 0; i < record->clips_count; ++i)
        {
            if (mesh->skin == NULL || (uint32_t)clip[i].first_frame + clip[i].frames_count > mesh->skin->frames_count) { return false; }
        }
        mesh->clips = clip;
        mesh->clips_count = record->clips_count;
    }
    return true;
}

// Whether a layer is in sr_3d_material_t::layer's range.
static bool sr_assets_layer_fits(int32_t layer)
{
    return layer >= -63 && layer <= 63;
}

// Makes every section's structs in the block, in an order in which what they refer to is
// made first.
static bool sr_assets_make(const sr_assets_pack_t* pack, sr_assets_t* assets, uint8_t* converted, sr_3d_submesh_t* submeshes, sr_3d_skin_t* skins)
{
    sr_assets_section_t* sections = assets->sections;

    sr_assets_section_t* textures = &sections[SR_ASSETS_TYPE_TEXTURE];
    for (uint32_t i = 0; i < textures->count; ++i)
    {
        if (!sr_assets_load_texture(pack, (const sr_assets_file_texture_t*)sr_assets_record(textures, i), (sr_backbuffer_t*)textures->objects + i, &converted)) { return false; }
    }

    sr_assets_section_t* sheets = &sections[SR_ASSETS_TYPE_SHEET];
    for (uint32_t i = 0; i < sheets->count; ++i)
    {
        const sr_assets_file_sheet_t* record = (const sr_assets_file_sheet_t*)sr_assets_record(sheets, i);
        if (record->texture >= textures->count) { return false; }
        sr_sprite_sheet_t* sheet = (sr_sprite_sheet_t*)sheets->objects + i;
        *sheet = (sr_sprite_sheet_t){ .image = (const sr_backbuffer_t*)textures->objects + record->texture, .x = record->x, .y = record->y,
            .w = record->w, .h = record->h, .stride_x = record->stride_x, .stride_y = record->stride_y, .columns = record->columns, .count = record->count };
        if (!sr_assets_sheet_fits(sheet)) { return false; }
    }

    sr_assets_section_t* sprites = &sections[SR_ASSETS_TYPE_SPRITE];
    for (uint32_t i = 0; i < sprites->count; ++i)
    {
        const sr_assets_file_sprite_t* record = (const sr_assets_file_sprite_t*)sr_assets_record(sprites, i);
        const int8_t layer = (int8_t)(sprites->record_size > SR_ASSETS_SPRITE_SIZE_NO_LAYER ? record->layer : 0);
        if (record->sheet >= sheets->count || !sr_assets_layer_fits(layer)) { return false; }
        *((sr_3d_sprite_t*)sprites->objects + i) = (sr_3d_sprite_t){ .sheet = (const sr_sprite_sheet_t*)sheets->objects + record->sheet,
            .size = { record->size[0], record->size[1] }, .anchor = record->anchor, .compositing = record->compositing, .color = sr_assets_pixel(record->color), .layer = layer };
    }

    sr_assets_section_t* materials = &sections[SR_ASSETS_TYPE_MATERIAL];
    for (uint32_t i = 0; i < materials->count; ++i)
    {
        const sr_assets_file_material_t* record = (const sr_assets_file_material_t*)sr_assets_record(materials, i);
        if ((record->texture != SR_ASSETS_NONE && record->texture >= textures->count) || !sr_assets_layer_fits(record->layer)) { return false; }
        *((sr_3d_material_t*)materials->objects + i) = (sr_3d_material_t){
            .ambient = { record->ambient[0], record->ambient[1], record->ambient[2] },
            .diffuse = { record->diffuse[0], record->diffuse[1], record->diffuse[2] },
            .specular = { record->specular[0], record->specular[1], record->specular[2] },
            .shininess = record->shininess, .transparency = record->transparency,
            .diffuse_map = record->texture == SR_ASSETS_NONE ? NULL : (const sr_backbuffer_t*)textures->objects + record->texture,
            .compositing = record->compositing, .texture_blend = record->texture_blend, .texture_wrap = record->texture_wrap,
            .shading = record->shading, .culling = record->culling, .perspective = record->perspective, .layer = record->layer,
            .depth_offset_factor = record->depth_offset_factor, .depth_offset_units = record->depth_offset_units };
    }

    sr_assets_section_t* clips = &sections[SR_ASSETS_TYPE_CLIP];
    for (uint32_t i = 0; i < clips->count; ++i)
    {
        const sr_assets_file_clip_t* record = (const sr_assets_file_clip_t*)sr_assets_record(clips, i);
        const void* times;
        if (record->frames_count == 0 || record->loops > 1 ||
            !sr_assets_array(pack, record->frame_times_offset, (uint32_t)record->frames_count + record->loops, 4, 4, true, &times) ||
            (times == NULL && record->frames_per_second <= 0))
        {
            return false;
        }
        *((sr_3d_animation_clip_t*)clips->objects + i) = (sr_3d_animation_clip_t){ .frame_times = (const sr_fixed_t*)times,
            .frames_per_second = record->frames_per_second, .first_frame = record->first_frame, .frames_count = record->frames_count, .loops = record->loops != 0 };
    }

    sr_assets_section_t* meshes = &sections[SR_ASSETS_TYPE_MESH];
    for (uint32_t i = 0; i < meshes->count; ++i)
    {
        if (!sr_assets_load_mesh(pack, assets, (const sr_assets_file_mesh_t*)sr_assets_record(meshes, i), (sr_3d_mesh_t*)meshes->objects + i, &submeshes, &skins)) { return false; }
    }

    sr_assets_section_t* fonts = &sections[SR_ASSETS_TYPE_FONT];
    for (uint32_t i = 0; i < fonts->count; ++i)
    {
        if (!sr_assets_load_font(pack, assets, (const sr_assets_file_font_t*)sr_assets_record(fonts, i), (sr_font_t*)fonts->objects + i)) { return false; }
    }
    return true;
}

// Rounds a size up to the block's alignment, which every struct in it is aligned to.
#define SR_ASSETS_ALIGN(n) (((uint64_t)(n) + 15u) & ~(uint64_t)15u)

sr_assets_t* sr_assets_load(const void* data, uint32_t size, sr_allocator_t allocator)
{
    assert(data != NULL);
    const sr_assets_file_header_t* header = (const sr_assets_file_header_t*)data;
    if (((uintptr_t)data & 3u) != 0 || size < sizeof(*header) || memcmp(header->magic, SR_ASSETS_MAGIC, 4) != 0 ||
        header->version != SR_ASSETS_FORMAT_VERSION || header->fixed_shift != SR_FIXED_SHIFT || header->size > size || header->size < sizeof(*header))
    {
        return NULL;
    }
    const sr_assets_pack_t pack = { (const uint8_t*)data, header->size };
    const void* directory;
    if (!sr_assets_array(&pack, header->sections_offset, header->sections_count, sizeof(sr_assets_file_section_t), 4, false, &directory)) { return NULL; }

    // The sections of the types this build knows, checked; the others skipped.
    sr_assets_t found;
    memset(&found, 0, sizeof(found));
    bool seen[SR_ASSETS_TYPES] = { false };
    for (uint32_t i = 0; i < header->sections_count; ++i)
    {
        const sr_assets_file_section_t* entry = (const sr_assets_file_section_t*)directory + i;
        if (entry->type >= SR_ASSETS_TYPES) { continue; }
        const uint32_t type = entry->type;
        const void* records;
        const void* ids;
        if (seen[type] || entry->record_size < sr_assets_smallest_record_sizes[type] || (entry->record_size & 3u) != 0 || entry->ids_count > entry->count ||
            !sr_assets_array(&pack, entry->records_offset, entry->count, entry->record_size, 4, false, &records) ||
            !sr_assets_array(&pack, entry->ids_offset, entry->ids_count, sizeof(sr_assets_file_id_t), 4, false, &ids))
        {
            return NULL;
        }
        const sr_assets_file_id_t* id = (const sr_assets_file_id_t*)ids;
        for (uint32_t j = 0; j < entry->ids_count; ++j)
        {
            if (id[j].index >= entry->count || (j > 0 && id[j].hash <= id[j - 1].hash)) { return NULL; }
        }
        seen[type] = true;
        sr_assets_section_t* section = &found.sections[type];
        section->records = (const uint8_t*)records;
        section->record_size = entry->record_size;
        section->count = entry->count;
        section->ids = id;
        section->ids_count = entry->ids_count;
        section->object_size = sr_assets_object_sizes[type];
    }

    // The block: the pack's own struct, then each type's structs, then the submeshes and
    // skins the meshes point to, then any converted pixels. The counts aren't checked yet, so their
    // sizes are added in 64 bits: past size_t's, a block would be smaller than what goes in it.
    uint64_t bytes = SR_ASSETS_ALIGN(sizeof(sr_assets_t));
    uint64_t offsets[SR_ASSETS_TYPES];
    for (uint32_t type = 0; type < SR_ASSETS_TYPES; ++type)
    {
        offsets[type] = bytes;
        bytes += SR_ASSETS_ALIGN((uint64_t)found.sections[type].count * sr_assets_object_sizes[type]);
    }
    uint64_t submeshes_count = 0;
    uint64_t skins_count = 0;
    const sr_assets_section_t* meshes = &found.sections[SR_ASSETS_TYPE_MESH];
    for (uint32_t i = 0; i < meshes->count; ++i)
    {
        const sr_assets_file_mesh_t* record = (const sr_assets_file_mesh_t*)sr_assets_record(meshes, i);
        submeshes_count += record->submeshes_count;
        skins_count += record->skin_vertices_offset != 0 ? 1u : 0u;
    }
    const uint64_t submeshes_offset = bytes;
    bytes += SR_ASSETS_ALIGN(submeshes_count * sizeof(sr_3d_submesh_t));
    const uint64_t skins_offset = bytes;
    bytes += SR_ASSETS_ALIGN(skins_count * sizeof(sr_3d_skin_t));
    const uint64_t pixels_offset = bytes;
#if !defined(SR_PIXEL_RGB565_SWAPPED)
    const sr_assets_section_t* textures = &found.sections[SR_ASSETS_TYPE_TEXTURE];
    for (uint32_t i = 0; i < textures->count; ++i)
    {
        const sr_assets_file_texture_t* record = (const sr_assets_file_texture_t*)sr_assets_record(textures, i);
        bytes += sr_assets_converted_size(record);
    }
#endif

    if (bytes != (size_t)bytes) { return NULL; }
    uint8_t* block = (uint8_t*)allocator.allocate(allocator.data, (size_t)bytes);
    if (block == NULL) { return NULL; }
    memset(block, 0, (size_t)bytes);
    sr_assets_t* assets = (sr_assets_t*)block;
    *assets = found;
    assets->allocator = allocator;
    for (uint32_t type = 0; type < SR_ASSETS_TYPES; ++type) { assets->sections[type].objects = block + offsets[type]; }
    if (!sr_assets_make(&pack, assets, block + pixels_offset, (sr_3d_submesh_t*)(block + submeshes_offset), (sr_3d_skin_t*)(block + skins_offset)))
    {
        allocator.free(allocator.data, block);
        return NULL;
    }
    return assets;
}

void sr_assets_unload(sr_assets_t* assets)
{
    if (assets == NULL) { return; }
    const sr_allocator_t allocator = assets->allocator;
    allocator.free(allocator.data, assets);
}

const void* sr_assets_get(const sr_assets_t* assets, sr_assets_type_t type, uint32_t id)
{
    assert(assets != NULL);
    if ((uint32_t)type >= SR_ASSETS_TYPES) { return NULL; }
    const sr_assets_section_t* section = &assets->sections[type];
    uint32_t first = 0;
    uint32_t end = section->ids_count;
    while (first < end)
    {
        const uint32_t middle = first + (end - first) / 2u;
        const uint32_t hash = section->ids[middle].hash;
        if (hash == id) { return section->objects + (size_t)section->ids[middle].index * section->object_size; }
        if (hash < id) { first = middle + 1u; } else { end = middle; }
    }
    return NULL;
}

#if SR_ASSETS_WRITER

#include <stdlib.h>

// The size of each type's records as written.
static const uint32_t sr_assets_record_sizes[SR_ASSETS_TYPES] =
{
    sizeof(sr_assets_file_texture_t), sizeof(sr_assets_file_sheet_t), sizeof(sr_assets_file_sprite_t),
    sizeof(sr_assets_file_material_t), sizeof(sr_assets_file_mesh_t), sizeof(sr_assets_file_clip_t), sizeof(sr_assets_file_font_t)
};

// A growing array of pointers or ids, doubling as it grows.
typedef struct
{
    void* items;
    uint32_t count;
    uint32_t capacity;
} sr_assets_writer_list_t;

typedef struct
{
    sr_allocator_t allocator;
    bool failed;
    sr_assets_writer_list_t objects[SR_ASSETS_TYPES];    // const void*: each type's structs, in record order.
    sr_assets_writer_list_t ids[SR_ASSETS_TYPES];        // sr_assets_file_id_t.
    uint32_t* first_clips;                                      // Each mesh's first clip.
    uint8_t* data;                                              // The pack as it is written.
    uint32_t size;
    uint32_t capacity;
} sr_assets_writer_t;

// Room for one more item of item_size bytes, or NULL if memory ran out.
static void* sr_assets_writer_grow(sr_assets_writer_t* writer, sr_assets_writer_list_t* list, uint32_t item_size)
{
    if (writer->failed) { return NULL; }
    if (list->count == list->capacity)
    {
        const uint32_t capacity = list->capacity == 0 ? 16u : list->capacity * 2u;
        void* items = writer->allocator.allocate(writer->allocator.data, (size_t)capacity * item_size);
        if (items == NULL) { writer->failed = true; return NULL; }
        if (list->items != NULL)
        {
            memcpy(items, list->items, (size_t)list->count * item_size);
            writer->allocator.free(writer->allocator.data, list->items);
        }
        list->items = items;
        list->capacity = capacity;
    }
    return (uint8_t*)list->items + (size_t)list->count++ * item_size;
}

// The index of an object of a type, added if it isn't there; SR_ASSETS_NONE for NULL.
static uint32_t sr_assets_writer_add(sr_assets_writer_t* writer, uint32_t type, const void* object)
{
    if (object == NULL) { return SR_ASSETS_NONE; }
    sr_assets_writer_list_t* list = &writer->objects[type];
    const void** items = (const void**)list->items;
    for (uint32_t i = 0; i < list->count; ++i) { if (items[i] == object) { return i; } }
    const void** room = (const void**)sr_assets_writer_grow(writer, list, sizeof(const void*));
    if (room == NULL) { return SR_ASSETS_NONE; }
    *room = object;
    return list->count - 1u;
}

static uint32_t sr_assets_writer_find(const sr_assets_writer_t* writer, uint32_t type, const void* object)
{
    const sr_assets_writer_list_t* list = &writer->objects[type];
    const void* const* items = (const void* const*)list->items;
    for (uint32_t i = 0; i < list->count; ++i) { if (items[i] == object) { return i; } }
    return SR_ASSETS_NONE;
}

static const void* sr_assets_writer_object(const sr_assets_writer_t* writer, uint32_t type, uint32_t index)
{
    return ((const void* const*)writer->objects[type].items)[index];
}

// Room for bytes more of the pack, 16-byte aligned: its offset, or 0 if memory ran out.
static uint32_t sr_assets_writer_reserve(sr_assets_writer_t* writer, size_t bytes)
{
    if (writer->failed) { return 0; }
    const uint32_t offset = (writer->size + 15u) & ~15u;
    const size_t end = (size_t)offset + bytes;
    if (end > UINT32_MAX) { writer->failed = true; return 0; }
    if (end > writer->capacity)
    {
        uint32_t capacity = writer->capacity == 0 ? 4096u : writer->capacity;
        while (capacity < end) { capacity = capacity > UINT32_MAX / 2u ? UINT32_MAX : capacity * 2u; }
        uint8_t* data = (uint8_t*)writer->allocator.allocate(writer->allocator.data, capacity);
        if (data == NULL) { writer->failed = true; return 0; }
        memset(data, 0, capacity);
        if (writer->data != NULL)
        {
            memcpy(data, writer->data, writer->size);
            writer->allocator.free(writer->allocator.data, writer->data);
        }
        writer->data = data;
        writer->capacity = capacity;
    }
    writer->size = (uint32_t)end;
    return offset;
}

// Appends an array: its offset, or 0 for none (NULL or empty).
static uint32_t sr_assets_writer_array(sr_assets_writer_t* writer, const void* array, size_t bytes)
{
    if (array == NULL || bytes == 0) { return 0; }
    const uint32_t offset = sr_assets_writer_reserve(writer, bytes);
    if (offset != 0) { memcpy(writer->data + offset, array, bytes); }
    return offset;
}

// A pixel of this build as a 565 value, red in the top 5 bits.
static uint16_t sr_assets_writer_565(sr_pixel_t pixel)
{
    uint8_t r, g, b;
    sr_unpack_pixel(pixel, &r, &g, &b);
    return (uint16_t)(((uint32_t)(r >> 3) << 11) | ((uint32_t)(g >> 2) << 5) | (uint32_t)(b >> 3));
}

static void sr_assets_writer_texture(sr_assets_writer_t* writer, const sr_backbuffer_t* image, sr_assets_file_texture_t* record)
{
    const uint32_t width = image->width;
    const uint32_t height = image->height;
    memset(record, 0, sizeof(*record));
    record->width = (uint16_t)width;
    record->height = (uint16_t)height;
    if ((image->type & sr_backbuffer_type_bitmap) != 0)
    {
        const bool msb = (image->type & sr_backbuffer_type_bitmap_msb) != 0;
        record->kind = msb ? SR_ASSETS_TEXTURE_BITMAP_MSB : SR_ASSETS_TEXTURE_BITMAP;
        record->pitch = image->pitch;
        const size_t bytes = msb ? ((size_t)image->pitch * height + 7u) / 8u : (size_t)image->pitch * height;
        record->pixels_offset = sr_assets_writer_array(writer, image->buffer, bytes);
        return;
    }
    assert((image->type & sr_backbuffer_type_pixmap) != 0);
    if ((image->type & sr_backbuffer_type_alpha) != 0)
    {
        record->kind = SR_ASSETS_TEXTURE_ALPHA;
        record->pitch = (uint16_t)(width * 4u);
        const uint32_t offset = sr_assets_writer_reserve(writer, (size_t)width * 4u * height);
        if (offset == 0) { return; }
        for (uint32_t y = 0; y < height; ++y)
        {
            const sr_alpha_texel_t* row = (const sr_alpha_texel_t*)(const void*)(image->buffer + (size_t)y * image->pitch);
            uint8_t* out = writer->data + offset + (size_t)y * width * 4u;
            for (uint32_t x = 0; x < width; ++x)
            {
                const uint16_t value = sr_assets_writer_565((sr_pixel_t)(row[x] & ((1u << SR_ALPHA_TEXEL_SHIFT) - 1u)));
                out[x * 4u] = (uint8_t)(value >> 8);
                out[x * 4u + 1u] = (uint8_t)value;
                out[x * 4u + 2u] = (uint8_t)SR_ALPHA_TEXEL_ALPHA(row[x]);
            }
        }
        record->pixels_offset = offset;
        return;
    }
    record->kind = SR_ASSETS_TEXTURE_PIXMAP;
    record->pitch = (uint16_t)(width * 2u);
    record->flags = (image->type & sr_backbuffer_type_keyed) != 0 ? (uint8_t)SR_ASSETS_TEXTURE_KEYED : 0u;
    record->key = sr_assets_writer_565(image->key);
    const uint32_t offset = sr_assets_writer_reserve(writer, (size_t)width * 2u * height);
    if (offset == 0) { return; }
    for (uint32_t y = 0; y < height; ++y)
    {
        const sr_pixel_t* row = (const sr_pixel_t*)(image->buffer + (size_t)y * image->pitch);
        uint8_t* out = writer->data + offset + (size_t)y * width * 2u;
        for (uint32_t x = 0; x < width; ++x)
        {
            const uint16_t value = sr_assets_writer_565(row[x]);
            out[x * 2u] = (uint8_t)(value >> 8);
            out[x * 2u + 1u] = (uint8_t)value;
        }
    }
    record->pixels_offset = offset;
}

static void sr_assets_writer_mesh(sr_assets_writer_t* writer, const sr_3d_mesh_t* mesh, uint32_t first_clip, sr_assets_file_mesh_t* record)
{
    const size_t vertices = mesh->vertices_count;
    memset(record, 0, sizeof(*record));
    record->positions_offset = sr_assets_writer_array(writer, mesh->positions, vertices * 3u * sizeof(int16_t));
    record->vertices_count = mesh->vertices_count;
    record->positions_range_log2 = mesh->positions_range_log2;
    for (uint32_t i = 0; i < 3; ++i)
    {
        record->positions_center[i] = mesh->positions_center[i];
        record->positions_extents[i] = mesh->positions_extents[i];
    }
    record->normals_offset = sr_assets_writer_array(writer, mesh->normals, vertices * 3u);
    record->texcoords0_offset = sr_assets_writer_array(writer, mesh->texcoords0, vertices * 2u * sizeof(uint16_t));
    record->texcoords0_scale = mesh->texcoords0_scale;
    record->colors_offset = sr_assets_writer_array(writer, mesh->colors, (size_t)mesh->colors_count * 4u);
    record->colors_count = mesh->colors != NULL ? mesh->colors_count : 0;
    record->vertex_colors_offset = sr_assets_writer_array(writer, mesh->vertex_colors, vertices);
    memcpy(record->color, mesh->color, sizeof(record->color));

    // The submeshes' records, then each one's arrays.
    assert(mesh->submeshes_count <= SR_3D_MESH_MAX_SUBMESHES);
    record->submeshes_count = mesh->submeshes_count;
    record->submeshes_offset = mesh->submeshes_count == 0 ? 0 : sr_assets_writer_reserve(writer, (size_t)mesh->submeshes_count * sizeof(sr_assets_file_submesh_t));
    sr_assets_file_submesh_t submesh_record;
    for (uint32_t i = 0; i < mesh->submeshes_count && record->submeshes_offset != 0; ++i)
    {
        const sr_3d_submesh_t* submesh = &mesh->submeshes[i];
        memset(&submesh_record, 0, sizeof(submesh_record));
        submesh_record.strips_offset = sr_assets_writer_array(writer, submesh->strips, (size_t)submesh->strips_count * sizeof(uint16_t));
        submesh_record.strips_count = submesh->strips_count;
        submesh_record.strip_lengths_offset = sr_assets_writer_array(writer, submesh->strip_lengths, (size_t)submesh->strip_lengths_count * sizeof(uint16_t));
        submesh_record.strip_lengths_count = submesh->strip_lengths_count;
        const size_t triangles = (size_t)submesh->strips_count - 2u * submesh->strip_lengths_count;
        submesh_record.triangle_colors_offset = sr_assets_writer_array(writer, submesh->triangle_colors, triangles);
        submesh_record.material = sr_assets_writer_find(writer, SR_ASSETS_TYPE_MATERIAL, submesh->material);
        if (!writer->failed) { memcpy(writer->data + record->submeshes_offset + i * sizeof(submesh_record), &submesh_record, sizeof(submesh_record)); }
    }

    const sr_3d_skin_t* skin = mesh->skin;
    if (skin != NULL)
    {
        record->skin_vertices_offset = sr_assets_writer_array(writer, skin->vertices, vertices * sizeof(sr_3d_skin_vertex_t));
        record->skin_frames_offset = sr_assets_writer_array(writer, skin->frames, (size_t)skin->frames_count * skin->bones_count * SR_3D_SKIN_BONE_SIZE * sizeof(int16_t));
        record->skin_rigid_count = skin->rigid_count;
        record->skin_frames_count = skin->frames_count;
        record->skin_bones_count = skin->bones_count;
    }
    record->first_clip = first_clip;
    record->clips_count = mesh->clips != NULL ? mesh->clips_count : 0;
}

static void sr_assets_writer_font(sr_assets_writer_t* writer, const sr_font_t* font, sr_assets_file_font_t* record)
{
    const uint32_t count = (uint32_t)font->last - font->first + 1u;
    memset(record, 0, sizeof(*record));
    record->glyphs_offset = sr_assets_writer_array(writer, font->glyphs, (size_t)count * sizeof(sr_glyph_t));
    record->texture = SR_ASSETS_NONE;
    if (font->format == sr_font_concat_bitmaps)
    {
        // sr_font_t doesn't say how many bytes of bits there are: as many as the glyphs reach.
        uint32_t bytes = 0;
        for (uint32_t i = 0; i < count; ++i)
        {
            const sr_glyph_t* glyph = &font->glyphs[i];
            if (glyph->width == 0 || glyph->height == 0) { continue; }
            const uint32_t end = glyph->x + ((uint32_t)glyph->width * glyph->height + 7u) / 8u;
            if (end > bytes) { bytes = end; }
        }
        record->bits_offset = sr_assets_writer_array(writer, font->data, bytes);
        record->bits_size = bytes;
    }
    else
    {
        record->texture = sr_assets_writer_find(writer, SR_ASSETS_TYPE_TEXTURE, font->data);
    }
    record->first = font->first;
    record->last = font->last;
    record->y_advance = font->y_advance;
    record->baseline = font->baseline;
    record->format = (uint8_t)font->format;
}

static int sr_assets_writer_compare(const void* a, const void* b)
{
    const uint32_t x = ((const sr_assets_file_id_t*)a)->hash;
    const uint32_t y = ((const sr_assets_file_id_t*)b)->hash;
    return x < y ? -1 : x > y ? 1 : 0;
}

// Writes the records of every section, and the arrays they point to, into the pack.
static void sr_assets_writer_records(sr_assets_writer_t* writer, const uint32_t* records_offsets)
{
    for (uint32_t type = 0; type < SR_ASSETS_TYPES; ++type)
    {
        for (uint32_t i = 0; i < writer->objects[type].count && !writer->failed; ++i)
        {
            const void* object = sr_assets_writer_object(writer, type, i);
            union
            {
                sr_assets_file_texture_t texture;
                sr_assets_file_sheet_t sheet;
                sr_assets_file_sprite_t sprite;
                sr_assets_file_material_t material;
                sr_assets_file_mesh_t mesh;
                sr_assets_file_clip_t clip;
                sr_assets_file_font_t font;
            } record;
            memset(&record, 0, sizeof(record));
            switch (type)
            {
            case SR_ASSETS_TYPE_TEXTURE:
                sr_assets_writer_texture(writer, (const sr_backbuffer_t*)object, &record.texture);
                break;
            case SR_ASSETS_TYPE_SHEET:
            {
                const sr_sprite_sheet_t* sheet = (const sr_sprite_sheet_t*)object;
                record.sheet = (sr_assets_file_sheet_t){ sr_assets_writer_find(writer, SR_ASSETS_TYPE_TEXTURE, sheet->image),
                    sheet->x, sheet->y, sheet->w, sheet->h, sheet->stride_x, sheet->stride_y, sheet->columns, sheet->count };
                break;
            }
            case SR_ASSETS_TYPE_SPRITE:
            {
                const sr_3d_sprite_t* sprite = (const sr_3d_sprite_t*)object;
                assert(sr_assets_layer_fits(sprite->layer));
                record.sprite = (sr_assets_file_sprite_t){ sr_assets_writer_find(writer, SR_ASSETS_TYPE_SHEET, sprite->sheet),
                    { sprite->size[0], sprite->size[1] }, sprite->anchor, sprite->compositing, sr_assets_writer_565(sprite->color), sprite->layer, { 0, 0, 0 } };
                break;
            }
            case SR_ASSETS_TYPE_MATERIAL:
            {
                const sr_3d_material_t* m = (const sr_3d_material_t*)object;
                assert(sr_assets_layer_fits(m->layer));
                record.material = (sr_assets_file_material_t){
                    { m->ambient.r, m->ambient.g, m->ambient.b }, { m->diffuse.r, m->diffuse.g, m->diffuse.b },
                    { m->specular.r, m->specular.g, m->specular.b }, m->shininess, m->transparency, m->depth_offset_factor, m->depth_offset_units,
                    sr_assets_writer_find(writer, SR_ASSETS_TYPE_TEXTURE, m->diffuse_map),
                    m->compositing, m->texture_blend, m->texture_wrap, m->shading, m->culling, m->perspective, m->layer, 0 };
                break;
            }
            case SR_ASSETS_TYPE_MESH:
                sr_assets_writer_mesh(writer, (const sr_3d_mesh_t*)object, writer->first_clips[i], &record.mesh);
                break;
            case SR_ASSETS_TYPE_FONT:
                sr_assets_writer_font(writer, (const sr_font_t*)object, &record.font);
                break;
            default:
            {
                const sr_3d_animation_clip_t* clip = (const sr_3d_animation_clip_t*)object;
                const size_t times = (size_t)clip->frames_count + (clip->loops ? 1u : 0u);
                record.clip = (sr_assets_file_clip_t){ sr_assets_writer_array(writer, clip->frame_times, times * sizeof(sr_fixed_t)),
                    clip->frames_per_second, clip->first_frame, clip->frames_count, clip->loops ? 1u : 0u, { 0, 0, 0 } };
                break;
            }
            }
            if (!writer->failed) { memcpy(writer->data + records_offsets[type] + (size_t)i * sr_assets_record_sizes[type], &record, sr_assets_record_sizes[type]); }
        }
    }
}

// Lays the pack out: the header, the sections, their records and ids, then the arrays.
static void sr_assets_writer_layout(sr_assets_writer_t* writer)
{
    const uint32_t header = sr_assets_writer_reserve(writer, sizeof(sr_assets_file_header_t));
    SR_UNUSED(header);
    const uint32_t sections = sr_assets_writer_reserve(writer, SR_ASSETS_TYPES * sizeof(sr_assets_file_section_t));
    uint32_t records_offsets[SR_ASSETS_TYPES];
    for (uint32_t type = 0; type < SR_ASSETS_TYPES; ++type)
    {
        const uint32_t count = writer->objects[type].count;
        const uint32_t ids_count = writer->ids[type].count;
        records_offsets[type] = count == 0 ? 0 : sr_assets_writer_reserve(writer, (size_t)count * sr_assets_record_sizes[type]);
        const uint32_t ids = sr_assets_writer_array(writer, writer->ids[type].items, (size_t)ids_count * sizeof(sr_assets_file_id_t));
        if (writer->failed) { return; }
        const sr_assets_file_section_t section = { (uint16_t)type, (uint16_t)sr_assets_record_sizes[type], count, records_offsets[type], ids_count, ids };
        memcpy(writer->data + sections + type * sizeof(section), &section, sizeof(section));
    }
    sr_assets_writer_records(writer, records_offsets);
    if (writer->failed) { return; }
    // The pack's end is 16-byte aligned, so that packs can be joined.
    sr_assets_writer_reserve(writer, 0);
    sr_assets_file_header_t file_header;
    memset(&file_header, 0, sizeof(file_header));
    memcpy(file_header.magic, SR_ASSETS_MAGIC, 4);
    file_header.version = SR_ASSETS_FORMAT_VERSION;
    file_header.fixed_shift = SR_FIXED_SHIFT;
    file_header.size = writer->size;
    file_header.sections_count = SR_ASSETS_TYPES;
    file_header.sections_offset = sections;
    memcpy(writer->data, &file_header, sizeof(file_header));
}

bool sr_assets_write(const sr_assets_entry_t* entries, uint32_t count, sr_allocator_t allocator, void** pack, uint32_t* size)
{
    assert(entries != NULL || count == 0);
    assert(pack != NULL && size != NULL);
    *pack = NULL;
    *size = 0;
    sr_assets_writer_t writer;
    memset(&writer, 0, sizeof(writer));
    writer.allocator = allocator;

    // The meshes, then their clips in order, so that each mesh's are a range.
    for (uint32_t i = 0; i < count; ++i)
    {
        if (entries[i].type == SR_ASSETS_TYPE_MESH) { sr_assets_writer_add(&writer, SR_ASSETS_TYPE_MESH, entries[i].asset); }
    }
    const uint32_t meshes = writer.objects[SR_ASSETS_TYPE_MESH].count;
    writer.first_clips = meshes == 0 ? NULL : (uint32_t*)allocator.allocate(allocator.data, meshes * sizeof(uint32_t));
    if (meshes != 0 && writer.first_clips == NULL) { writer.failed = true; }
    for (uint32_t i = 0; i < meshes && !writer.failed; ++i)
    {
        const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)sr_assets_writer_object(&writer, SR_ASSETS_TYPE_MESH, i);
        writer.first_clips[i] = writer.objects[SR_ASSETS_TYPE_CLIP].count;
        // Each clip added as it is, even one equal to another mesh's, so that the range holds.
        for (uint32_t j = 0; mesh->clips != NULL && j < mesh->clips_count; ++j)
        {
            const void** room = (const void**)sr_assets_writer_grow(&writer, &writer.objects[SR_ASSETS_TYPE_CLIP], sizeof(const void*));
            if (room != NULL) { *room = &mesh->clips[j]; }
        }
    }
    // The other entries, then what they point to: a sprite's sheet before the sheets' images,
    // the meshes' materials before the materials' textures, and the fonts' images.
    for (uint32_t i = 0; i < count; ++i)
    {
        if (entries[i].type != SR_ASSETS_TYPE_MESH) { sr_assets_writer_add(&writer, (uint32_t)entries[i].type, entries[i].asset); }
    }
    for (uint32_t i = 0; i < writer.objects[SR_ASSETS_TYPE_SPRITE].count; ++i)
    {
        sr_assets_writer_add(&writer, SR_ASSETS_TYPE_SHEET, ((const sr_3d_sprite_t*)sr_assets_writer_object(&writer, SR_ASSETS_TYPE_SPRITE, i))->sheet);
    }
    for (uint32_t i = 0; i < writer.objects[SR_ASSETS_TYPE_SHEET].count; ++i)
    {
        sr_assets_writer_add(&writer, SR_ASSETS_TYPE_TEXTURE, ((const sr_sprite_sheet_t*)sr_assets_writer_object(&writer, SR_ASSETS_TYPE_SHEET, i))->image);
    }
    for (uint32_t i = 0; i < meshes; ++i)
    {
        const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)sr_assets_writer_object(&writer, SR_ASSETS_TYPE_MESH, i);
        for (uint32_t j = 0; j < mesh->submeshes_count; ++j) { sr_assets_writer_add(&writer, SR_ASSETS_TYPE_MATERIAL, mesh->submeshes[j].material); }
    }
    for (uint32_t i = 0; i < writer.objects[SR_ASSETS_TYPE_MATERIAL].count; ++i)
    {
        sr_assets_writer_add(&writer, SR_ASSETS_TYPE_TEXTURE, ((const sr_3d_material_t*)sr_assets_writer_object(&writer, SR_ASSETS_TYPE_MATERIAL, i))->diffuse_map);
    }
    for (uint32_t i = 0; i < writer.objects[SR_ASSETS_TYPE_FONT].count; ++i)
    {
        const sr_font_t* font = (const sr_font_t*)sr_assets_writer_object(&writer, SR_ASSETS_TYPE_FONT, i);
        if (font->format != sr_font_concat_bitmaps) { sr_assets_writer_add(&writer, SR_ASSETS_TYPE_TEXTURE, font->data); }
    }

    // The ids, sorted, each once.
    for (uint32_t i = 0; i < count && !writer.failed; ++i)
    {
        const uint32_t type = (uint32_t)entries[i].type;
        assert(type < SR_ASSETS_TYPES && entries[i].name != NULL);
        sr_assets_file_id_t* id = (sr_assets_file_id_t*)sr_assets_writer_grow(&writer, &writer.ids[type], sizeof(sr_assets_file_id_t));
        if (id != NULL) { *id = (sr_assets_file_id_t){ sr_assets_hash(entries[i].name), sr_assets_writer_find(&writer, type, entries[i].asset) }; }
    }
    bool written = !writer.failed;
    for (uint32_t type = 0; type < SR_ASSETS_TYPES && written; ++type)
    {
        sr_assets_file_id_t* ids = (sr_assets_file_id_t*)writer.ids[type].items;
        if (ids == NULL) { continue; }
        qsort(ids, writer.ids[type].count, sizeof(*ids), sr_assets_writer_compare);
        for (uint32_t i = 1; i < writer.ids[type].count; ++i) { if (ids[i].hash == ids[i - 1].hash) { written = false; } }
    }

    if (written) { sr_assets_writer_layout(&writer); }
    written = written && !writer.failed;
    for (uint32_t type = 0; type < SR_ASSETS_TYPES; ++type)
    {
        if (writer.objects[type].items != NULL) { allocator.free(allocator.data, writer.objects[type].items); }
        if (writer.ids[type].items != NULL) { allocator.free(allocator.data, writer.ids[type].items); }
    }
    if (writer.first_clips != NULL) { allocator.free(allocator.data, writer.first_clips); }
    if (!written)
    {
        if (writer.data != NULL) { allocator.free(allocator.data, writer.data); }
        return false;
    }
    *pack = writer.data;
    *size = writer.size;
    return true;
}

#endif // SR_ASSETS_WRITER

#endif // SR_ASSETS_IMPLEMENTATION

/*
    zlib License

    Copyright (c) 2026 Michael Steliaros

    This software is provided 'as-is', without any express or implied
    warranty. In no event will the authors be held liable for any damages
    arising from the use of this software.

    Permission is granted to anyone to use this software for any purpose,
    including commercial applications, and to alter it and redistribute it
    freely, subject to the following restrictions:

    1. The origin of this software must not be misrepresented; you must not
       claim that you wrote the original software. If you use this software
       in a product, an acknowledgment in the product documentation would be
       appreciated but is not required.
    2. Altered source versions must be plainly marked as such, and must not be
       misrepresented as being the original software.
    3. This notice may not be removed or altered from any source distribution.
*/
