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
 *  Asset packs: textures, sprite sheets, sprites, materials, meshes and their animation clips in
 *  one file, read in place, in a single header.
 *
 *  - **Loading:** sr_assets_load() takes a pack's bytes, typically a file mapped by the platform,
 *    and makes the library's own structs for everything in it (sr_backbuffer_t, sr_sprite_sheet_t,
 *    sr_3d_sprite_t, sr_3d_material_t, sr_3d_mesh_t, sr_3d_animation_clip_t) in one allocation.
 *    Their arrays (positions, strips, key frames, pixels) stay in the pack and are read in place.
 *  - **Finding:** sr_assets_get() gives an asset by type and id. An id is a hash of the asset's
 *    name (sr_assets_hash()), so it can be a constant the exporter generates or a name hashed as
 *    the program runs.
 *  - **Sharing:** assets in a pack refer to each other, so submeshes share materials, and
 *    materials and sprite sheets share textures.
 *  - **The format** is the structs sr_assets_file_*_t, little-endian. sr_assets_writer.h writes it
 *    from the library's structs, and mesh_3d_unity_exporter from Unity.
 *
 *  Pixmaps are stored as SR_PIXEL_RGB565_SWAPPED, every board's panel format, and read in
 *  place in builds of that format. Other builds convert them once, as the pack loads.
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
    SR_ASSETS_TYPE_CLIP = 5         ///< An animation clip of a mesh (sr_3d_animation_clip_t), named "<mesh>/<clip>".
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

/**
 *  The pack format's version this build reads and sr_assets_writer.h writes. A change that older
 *  loaders can't read raises it; a new type, or fields at a record's end, doesn't.
 */
#define SR_ASSETS_FORMAT_VERSION 1

/** sr_assets_file_header_t::magic: "SRPK". */
#define SR_ASSETS_MAGIC "SRPK"

/** An index in a record that refers to nothing, such as a material without a texture. */
#define SR_ASSETS_NONE 0xffffffffu

/**
 *  sr_assets_file_texture_t::kind: a pixmap of SR_PIXEL_RGB565_SWAPPED pixels, each two bytes,
 *  the 565 value's high byte first.
 */
#define SR_ASSETS_TEXTURE_PIXMAP 0
/** sr_assets_file_texture_t::kind: a bitmap, bit 0 leftmost, rows padded to whole bytes. */
#define SR_ASSETS_TEXTURE_BITMAP 1
/** sr_assets_file_texture_t::kind: a bitmap in Adafruit GFX's layout (sr_backbuffer_type_bitmap_msb). */
#define SR_ASSETS_TEXTURE_BITMAP_MSB 2

/**
 *  A pack's header, at its start. A pack is a header, a directory of sections, one a type, and
 *  the arrays they point to:
 *  @code
 *  header | sections | texture records | ... | ids | ... | positions | strips | pixels | ...
 *  @endcode
 *  Every number is little-endian. Every offset is in bytes from the pack's start, and 0 means
 *  none. Arrays start on 16-byte boundaries. Records refer to each other by index in their
 *  section, or SR_ASSETS_NONE.
 */
typedef struct
{
    char magic[4];              ///< SR_ASSETS_MAGIC, without its 0.
    uint16_t version;           ///< SR_ASSETS_FORMAT_VERSION.
    uint16_t fixed_shift;       ///< The SR_FIXED_SHIFT of its fixed-point values: a build of another doesn't load it.
    uint32_t size;              ///< The pack's size in bytes.
    uint32_t sections_count;    ///< How many sections there are.
    uint32_t sections_offset;   ///< Where the sections are (sr_assets_file_section_t).
    uint32_t reserved[3];       ///< 0.
} sr_assets_file_header_t;

/**
 *  A section: every asset of one type. At most one a type.
 */
typedef struct
{
    uint16_t type;              ///< Its type: an sr_assets_type_t.
    uint16_t record_size;       ///< Each record's size in bytes, a multiple of 4: at least its struct's, so that later versions can add fields at the end.
    uint32_t count;             ///< How many records there are.
    uint32_t records_offset;    ///< Where the records are.
    uint32_t ids_count;         ///< How many ids there are: one a named record. An unnamed record, such as a material only a mesh uses, is reached only through what refers to it.
    uint32_t ids_offset;        ///< Where the ids are (sr_assets_file_id_t), in increasing order of hash, each hash once.
} sr_assets_file_section_t;

/** An asset's id and its record. */
typedef struct
{
    uint32_t hash;              ///< sr_assets_hash() of its name.
    uint32_t index;             ///< Its record in the section.
} sr_assets_file_id_t;

/** A texture: an sr_backbuffer_t of the pack's pixels. */
typedef struct
{
    uint16_t width;             ///< Its width in pixels, at least 1.
    uint16_t height;            ///< Its height in pixels, at least 1.
    uint16_t pitch;             ///< How far apart rows are: in bytes, at least width * 2 for a pixmap and (width + 7) / 8 for a bitmap; in bits for SR_ASSETS_TEXTURE_BITMAP_MSB, at least width.
    uint8_t kind;               ///< SR_ASSETS_TEXTURE_PIXMAP, SR_ASSETS_TEXTURE_BITMAP or SR_ASSETS_TEXTURE_BITMAP_MSB.
    uint8_t reserved0;          ///< 0.
    uint16_t transparent;       ///< A pixmap's chroma key, as a 565 value: red in the top 5 bits.
    uint16_t reserved1;         ///< 0.
    uint32_t pixels_offset;     ///< Where its pixels are: pitch * height bytes, or (pitch * height + 7) / 8 for SR_ASSETS_TEXTURE_BITMAP_MSB.
} sr_assets_file_texture_t;

/** A sprite sheet: sr_sprite_sheet_t, its image a texture. */
typedef struct
{
    uint32_t texture;           ///< Its texture's index.
    int16_t x;                  ///< sr_sprite_sheet_t::x.
    int16_t y;                  ///< sr_sprite_sheet_t::y.
    int16_t w;                  ///< sr_sprite_sheet_t::w.
    int16_t h;                  ///< sr_sprite_sheet_t::h.
    int16_t stride_x;           ///< sr_sprite_sheet_t::stride_x.
    int16_t stride_y;           ///< sr_sprite_sheet_t::stride_y.
    uint16_t columns;           ///< sr_sprite_sheet_t::columns.
    uint16_t count;             ///< sr_sprite_sheet_t::count.
} sr_assets_file_sheet_t;

/** A 3D sprite: sr_3d_sprite_t, its sheet a sheet's index. */
typedef struct
{
    uint32_t sheet;             ///< Its sheet's index.
    int32_t size[2];            ///< sr_3d_sprite_t::size.
    uint8_t anchor;             ///< sr_3d_sprite_t::anchor.
    uint8_t compositing;        ///< sr_3d_sprite_t::compositing.
    uint16_t color;             ///< sr_3d_sprite_t::color, as a 565 value.
} sr_assets_file_sprite_t;

/** A material: sr_3d_material_t, its diffuse map a texture's index. */
typedef struct
{
    int32_t ambient[3];             ///< sr_3d_material_t::ambient: red, green and blue.
    int32_t diffuse[3];             ///< sr_3d_material_t::diffuse.
    int32_t specular[3];            ///< sr_3d_material_t::specular.
    int32_t shininess;              ///< sr_3d_material_t::shininess.
    int32_t alpha;                  ///< sr_3d_material_t::alpha.
    int32_t depth_offset_factor;    ///< sr_3d_material_t::depth_offset_factor.
    int32_t depth_offset_units;     ///< sr_3d_material_t::depth_offset_units.
    uint32_t texture;               ///< Its diffuse map's index, or SR_ASSETS_NONE.
    uint8_t compositing;            ///< sr_3d_material_t::compositing.
    uint8_t texture_blend;          ///< sr_3d_material_t::texture_blend.
    uint8_t texture_wrap;           ///< sr_3d_material_t::texture_wrap.
    uint8_t shading;                ///< sr_3d_material_t::shading.
    uint8_t culling;                ///< sr_3d_material_t::culling.
    uint8_t perspective;            ///< sr_3d_material_t::perspective.
    uint8_t reserved[2];            ///< 0.
} sr_assets_file_material_t;

/** A submesh: sr_3d_submesh_t, in an array its mesh points to. */
typedef struct
{
    uint32_t strips_offset;             ///< sr_3d_submesh_t::strips: strips_count uint16_t.
    uint16_t strips_count;              ///< sr_3d_submesh_t::strips_count.
    uint16_t strip_lengths_count;       ///< sr_3d_submesh_t::strip_lengths_count.
    uint32_t strip_lengths_offset;      ///< sr_3d_submesh_t::strip_lengths: strip_lengths_count uint16_t.
    uint32_t triangle_colors_offset;    ///< sr_3d_submesh_t::triangle_colors, or 0: strips_count - 2 * strip_lengths_count bytes.
    uint32_t material;                  ///< Its material's index, or SR_ASSETS_NONE to skip the submesh.
} sr_assets_file_submesh_t;

/** A mesh: sr_3d_mesh_t, with its submeshes, its skin and a range of the clips. */
typedef struct
{
    uint32_t positions_offset;          ///< sr_3d_mesh_t::positions: vertices_count * 3 int16_t.
    uint16_t vertices_count;            ///< sr_3d_mesh_t::vertices_count.
    int8_t positions_range_log2;        ///< sr_3d_mesh_t::positions_range_log2.
    uint8_t reserved0;                  ///< 0.
    int32_t positions_center[3];        ///< sr_3d_mesh_t::positions_center.
    int32_t positions_extents[3];       ///< sr_3d_mesh_t::positions_extents.
    uint32_t normals_offset;            ///< sr_3d_mesh_t::normals, or 0: vertices_count * 3 int8_t.
    uint32_t texcoords0_offset;         ///< sr_3d_mesh_t::texcoords0, or 0: vertices_count * 2 uint16_t.
    int32_t texcoords0_scale;           ///< sr_3d_mesh_t::texcoords0_scale.
    uint32_t colors_offset;             ///< sr_3d_mesh_t::colors, or 0: colors_count * 4 bytes.
    uint16_t colors_count;              ///< sr_3d_mesh_t::colors_count, at most 256.
    uint16_t submeshes_count;           ///< sr_3d_mesh_t::submeshes_count.
    uint32_t vertex_colors_offset;      ///< sr_3d_mesh_t::vertex_colors, or 0: vertices_count bytes.
    uint8_t color[4];                   ///< sr_3d_mesh_t::color.
    uint32_t submeshes_offset;          ///< Its submeshes (sr_assets_file_submesh_t), submeshes_count of them.
    uint32_t skin_vertices_offset;      ///< sr_3d_skin_t::vertices, 3 bytes each (sr_3d_skin_vertex_t), vertices_count of them; or 0 for no skin.
    uint32_t skin_frames_offset;        ///< sr_3d_skin_t::frames: skin_frames_count * skin_bones_count * SR_3D_SKIN_BONE_SIZE int16_t.
    uint16_t skin_rigid_count;          ///< sr_3d_skin_t::rigid_count.
    uint16_t skin_frames_count;         ///< sr_3d_skin_t::frames_count.
    uint8_t skin_bones_count;           ///< sr_3d_skin_t::bones_count.
    uint8_t reserved1[3];               ///< 0.
    uint32_t first_clip;                ///< sr_3d_mesh_t::clips: its first clip's index in the clips' section.
    uint16_t clips_count;               ///< sr_3d_mesh_t::clips_count: they follow one another from first_clip.
    uint16_t reserved2;                 ///< 0.
} sr_assets_file_mesh_t;

/** An animation clip: sr_3d_animation_clip_t. */
typedef struct
{
    uint32_t frame_times_offset;    ///< sr_3d_animation_clip_t::frame_times, or 0: frames_count int32_t, plus one if it loops.
    int32_t frames_per_second;      ///< sr_3d_animation_clip_t::frames_per_second.
    uint16_t first_frame;           ///< sr_3d_animation_clip_t::first_frame.
    uint16_t frames_count;          ///< sr_3d_animation_clip_t::frames_count.
    uint8_t loops;                  ///< sr_3d_animation_clip_t::loops: 0 or 1.
    uint8_t reserved[3];            ///< 0.
} sr_assets_file_clip_t;

#ifdef  __cplusplus
}
#endif

#endif // SR_ASSETS_H_

// Compiled once in the file that defines SR_ASSETS_IMPLEMENTATION, however many of its
// includes reach this header.
#if defined(SR_ASSETS_IMPLEMENTATION) && !defined(SR_ASSETS_IMPLEMENTED_)
#define SR_ASSETS_IMPLEMENTED_

#include <string.h>

// The records' sizes are the format's: a change to one is a new version.
typedef char sr_assets_check_header_[sizeof(sr_assets_file_header_t) == 32 ? 1 : -1];
typedef char sr_assets_check_section_[sizeof(sr_assets_file_section_t) == 20 ? 1 : -1];
typedef char sr_assets_check_texture_[sizeof(sr_assets_file_texture_t) == 16 ? 1 : -1];
typedef char sr_assets_check_sheet_[sizeof(sr_assets_file_sheet_t) == 20 ? 1 : -1];
typedef char sr_assets_check_sprite_[sizeof(sr_assets_file_sprite_t) == 16 ? 1 : -1];
typedef char sr_assets_check_material_[sizeof(sr_assets_file_material_t) == 64 ? 1 : -1];
typedef char sr_assets_check_submesh_[sizeof(sr_assets_file_submesh_t) == 20 ? 1 : -1];
typedef char sr_assets_check_mesh_[sizeof(sr_assets_file_mesh_t) == 88 ? 1 : -1];
typedef char sr_assets_check_clip_[sizeof(sr_assets_file_clip_t) == 16 ? 1 : -1];
// A skin's vertices are read in place, 3 bytes each.
typedef char sr_assets_check_skin_vertex_[sizeof(sr_3d_skin_vertex_t) == 3 ? 1 : -1];

// The types this build knows: SR_ASSETS_TYPE_CLIP is the last.
#define SR_ASSETS_TYPES 6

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
    sizeof(sr_3d_material_t), sizeof(sr_3d_mesh_t), sizeof(sr_3d_animation_clip_t)
};

// The smallest record each type's section can have.
static const uint32_t sr_assets_record_sizes[SR_ASSETS_TYPES] =
{
    sizeof(sr_assets_file_texture_t), sizeof(sr_assets_file_sheet_t), sizeof(sr_assets_file_sprite_t),
    sizeof(sr_assets_file_material_t), sizeof(sr_assets_file_mesh_t), sizeof(sr_assets_file_clip_t)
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

static bool sr_assets_load_texture(const sr_assets_pack_t* pack, const sr_assets_file_texture_t* record, sr_backbuffer_t* texture, sr_pixel_t** converted)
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
    texture->transparent = sr_assets_pixel(record->transparent);
#if !defined(SR_PIXEL_RGB565_SWAPPED)
    // Other builds read their own pixels, converted into the block.
    if (record->kind == SR_ASSETS_TEXTURE_PIXMAP)
    {
        sr_pixel_t* out = *converted;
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
        *converted = out + (size_t)width * height;
    }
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

// Makes every section's structs in the block, in an order in which what they refer to is
// made first.
static bool sr_assets_make(const sr_assets_pack_t* pack, sr_assets_t* assets, sr_pixel_t* converted, sr_3d_submesh_t* submeshes, sr_3d_skin_t* skins)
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
        if (record->sheet >= sheets->count) { return false; }
        *((sr_3d_sprite_t*)sprites->objects + i) = (sr_3d_sprite_t){ .sheet = (const sr_sprite_sheet_t*)sheets->objects + record->sheet,
            .size = { record->size[0], record->size[1] }, .anchor = record->anchor, .compositing = record->compositing, .color = sr_assets_pixel(record->color) };
    }

    sr_assets_section_t* materials = &sections[SR_ASSETS_TYPE_MATERIAL];
    for (uint32_t i = 0; i < materials->count; ++i)
    {
        const sr_assets_file_material_t* record = (const sr_assets_file_material_t*)sr_assets_record(materials, i);
        if (record->texture != SR_ASSETS_NONE && record->texture >= textures->count) { return false; }
        *((sr_3d_material_t*)materials->objects + i) = (sr_3d_material_t){
            .ambient = { record->ambient[0], record->ambient[1], record->ambient[2] },
            .diffuse = { record->diffuse[0], record->diffuse[1], record->diffuse[2] },
            .specular = { record->specular[0], record->specular[1], record->specular[2] },
            .shininess = record->shininess, .alpha = record->alpha,
            .diffuse_map = record->texture == SR_ASSETS_NONE ? NULL : (const sr_backbuffer_t*)textures->objects + record->texture,
            .compositing = record->compositing, .texture_blend = record->texture_blend, .texture_wrap = record->texture_wrap,
            .shading = record->shading, .culling = record->culling, .perspective = record->perspective,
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
    return true;
}

// Rounds a size up to the block's alignment, which every struct in it is aligned to.
#define SR_ASSETS_ALIGN(n) (((n) + 15u) & ~(size_t)15u)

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
        if (seen[type] || entry->record_size < sr_assets_record_sizes[type] || (entry->record_size & 3u) != 0 || entry->ids_count > entry->count ||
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
    // skins the meshes point to, then any converted pixels.
    size_t bytes = SR_ASSETS_ALIGN(sizeof(sr_assets_t));
    size_t offsets[SR_ASSETS_TYPES];
    for (uint32_t type = 0; type < SR_ASSETS_TYPES; ++type)
    {
        offsets[type] = bytes;
        bytes += SR_ASSETS_ALIGN((size_t)found.sections[type].count * sr_assets_object_sizes[type]);
    }
    uint32_t submeshes_count = 0;
    uint32_t skins_count = 0;
    const sr_assets_section_t* meshes = &found.sections[SR_ASSETS_TYPE_MESH];
    for (uint32_t i = 0; i < meshes->count; ++i)
    {
        const sr_assets_file_mesh_t* record = (const sr_assets_file_mesh_t*)sr_assets_record(meshes, i);
        submeshes_count += record->submeshes_count;
        skins_count += record->skin_vertices_offset != 0 ? 1u : 0u;
    }
    const size_t submeshes_offset = bytes;
    bytes += SR_ASSETS_ALIGN((size_t)submeshes_count * sizeof(sr_3d_submesh_t));
    const size_t skins_offset = bytes;
    bytes += SR_ASSETS_ALIGN((size_t)skins_count * sizeof(sr_3d_skin_t));
    const size_t pixels_offset = bytes;
#if !defined(SR_PIXEL_RGB565_SWAPPED)
    const sr_assets_section_t* textures = &found.sections[SR_ASSETS_TYPE_TEXTURE];
    for (uint32_t i = 0; i < textures->count; ++i)
    {
        const sr_assets_file_texture_t* record = (const sr_assets_file_texture_t*)sr_assets_record(textures, i);
        if (record->kind == SR_ASSETS_TEXTURE_PIXMAP) { bytes += (size_t)record->width * record->height * sizeof(sr_pixel_t); }
    }
#endif

    uint8_t* block = (uint8_t*)allocator.allocate(allocator.data, bytes);
    if (block == NULL) { return NULL; }
    memset(block, 0, bytes);
    sr_assets_t* assets = (sr_assets_t*)block;
    *assets = found;
    assets->allocator = allocator;
    for (uint32_t type = 0; type < SR_ASSETS_TYPES; ++type) { assets->sections[type].objects = block + offsets[type]; }
    if (!sr_assets_make(&pack, assets, (sr_pixel_t*)(block + pixels_offset), (sr_3d_submesh_t*)(block + submeshes_offset), (sr_3d_skin_t*)(block + skins_offset)))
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
