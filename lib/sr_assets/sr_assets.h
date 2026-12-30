// SPDX-License-Identifier: Zlib
// Copyright (c) 2026 Michael Steliaros. The licence is at the end of this file.

#ifndef SR_ASSETS_H_
#define SR_ASSETS_H_

#include "sr_3d.h"
#include "sr_3d_scene.h"
#include <stddef.h>
#include <stdint.h>

// Released with one version of sr_backbuffer.h, this one's: a copy from another release may not
// match it.
#if SR_BACKBUFFER_VERSION != 0x010100
#error "sr_assets.h needs the sr_backbuffer.h of its own release, 1.1.0"
#endif

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *  @file sr_assets.h
 *  Stores textures, sprite sheets, sprites, materials, meshes and their animation clips, fonts,
 *  prefabs and scenes in asset packs. The library reads the data in place; implementation is in
 *  this single header.
 *
 *  - **Loading:** sr_assets_load() takes a pack's bytes, typically a file mapped by the platform,
 *    and makes the library's own structs for everything in it (sr_backbuffer_t, sr_sprite_sheet_t,
 *    sr_3d_sprite_t, sr_3d_material_t, sr_3d_mesh_t, sr_3d_animation_clip_t, sr_font_t,
 *    sr_3d_prefab_t, sr_3d_scene_t) in one allocation. Their arrays (positions, strips, key
 *    frames, pixels, glyphs, sheets' tables, nodes) stay in the pack and are read in place. A pack that is damaged,
 *    or that this build can't read, doesn't load, and sr_assets_error_t says why.
 *  - **Finding:** sr_assets_get() gives an asset by type and id. An id is a hash of the asset's
 *    name (sr_assets_hash()), so it can be a constant the exporter generates or a name hashed as
 *    the program runs. sr_assets_count() and sr_assets_at() list the named assets of a type, for
 *    example to show a pack's contents in a viewer.
 *  - **Sharing:** assets in a pack refer to each other, so submeshes share materials, and
 *    materials, sprite sheets and fonts share textures. Prefabs share the meshes and sprites that
 *    their nodes hold, and scenes their environments.
 *  - **Writing:** sr_assets_write() makes a pack from the library's structs, in builds with
 *    SR_ASSETS_WRITER: tools and tests. unity_exporter writes packs from Unity. The
 *    format is internal: this file's implementation describes it.
 *
 *  Pixmaps are stored as SR_PIXEL_RGB565_SWAPPED, every board's panel format, and read in
 *  place in builds of that format, alpha pixmaps (sr_backbuffer_type_alpha) and mipmaps
 *  (sr_backbuffer_t::mipmaps_count) included. Other builds convert them once, as the pack loads.
 *
 *  It needs sr_backbuffer.h, sr_3d.h and sr_3d_scene.h, though of the last only the types: a
 *  program that uses no prefab or scene needn't build its implementation. Define
 *  SR_ASSETS_IMPLEMENTATION before including it in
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
    SR_ASSETS_TYPE_FONT = 6,        ///< A font (sr_font_t): its glyphs, and a pixmap or bitmap font's image a texture.
    SR_ASSETS_TYPE_PREFAB = 7,      ///< A prefab (sr_3d_prefab_t), with its nodes, their cameras, lights and particles, and its animations. Its clips are found by their index.
    SR_ASSETS_TYPE_SCENE = 8,       ///< A scene (sr_3d_scene_t), with its fog.
    SR_ASSETS_TYPE_NAMES = 9        ///< Not an asset type. This section holds the names of the pack's ids, if the pack was written with names (sr_assets_name()). sr_assets_get() returns NULL for this type.
} sr_assets_type_t;

/** A loaded pack: see sr_assets_load(). Its fields are internal. */
typedef struct sr_assets_t sr_assets_t;

/** Why a pack didn't load, as far as a program would act on it: see sr_assets_error_t. */
typedef enum
{
    SR_ASSETS_ERROR_NONE = 0,       ///< The pack loaded.
    SR_ASSETS_ERROR_NOT_A_PACK,     ///< The bytes aren't a pack's or aren't 4-byte aligned, or the pack's header is damaged.
    SR_ASSETS_ERROR_VERSION,        ///< The pack was written in a format version that this build can't read, which is in sr_assets_error_t::value.
    SR_ASSETS_ERROR_FIXED_SHIFT,    ///< The pack was written for another SR_FIXED_SHIFT, which is in sr_assets_error_t::value.
    SR_ASSETS_ERROR_TRUNCATED,      ///< The pack is longer than the bytes given. Its size is in sr_assets_error_t::value.
    SR_ASSETS_ERROR_MEMORY,         ///< The block couldn't be allocated.
    SR_ASSETS_ERROR_INVALID         ///< A section of the pack, or an asset in it, fails a check: sr_assets_error_t says which.
} sr_assets_error_kind_t;

/**
 *  Why sr_assets_load() refused a pack: the first check that failed, and what failed it.
 *  sr_assets_error_text() writes it as text. The fields from type on are only for
 *  SR_ASSETS_ERROR_INVALID.
 */
typedef struct
{
    sr_assets_error_kind_t kind;    ///< What went wrong.
    const char* reason;             ///< The check that failed, in English, such as "more than 256 colors": a constant. NULL if the pack loaded.
    int32_t value;                  ///< The value that was refused, as the pack stores it (fixed point as its bits), or 0 where the reason has none. For an animation's channel, the channel's index.
    sr_assets_type_t type;          ///< The type of the section, and so of the asset. SR_ASSETS_TYPE_NAMES for the names.
    int32_t index;                  ///< The asset's index in its section, where unnamed assets count too, or -1 if the section itself is refused.
    uint32_t id;                    ///< The asset's id, or 0 if it has none.
    const char* name;               ///< The asset's name, or NULL if the pack doesn't store it. It points into the pack's bytes, and is valid while they are.
    const char* part;               ///< The kind of part of the asset that was refused, such as "submesh" or "node": a constant. NULL for the asset itself.
    uint32_t part_index;            ///< The part's index among the asset's parts of its kind.
} sr_assets_error_t;

/**
 *  sr_assets_load()'s last argument and the optional ones after it, given by name. Those left out
 *  are zero, which means their defaults.
 */
typedef struct
{
    sr_allocator_t allocator;       ///< The allocator the block comes from: sr_assets_load()'s last positional argument.
    sr_assets_error_t* error;       ///< Receives why the pack didn't load, or SR_ASSETS_ERROR_NONE if it did. NULL, the default, if it isn't needed.
} sr_assets_load_args_t;

/**
 *  Loads a pack: checks it, and makes a struct for each asset in it, in one block from the
 *  allocator. The structs point into the pack's bytes, which must stay valid and unchanged until
 *  sr_assets_unload(). So must the structs' pointers: an asset is the same struct, at the same
 *  address, for as long as the pack is loaded.
 *
 *  Loading fails if a pack is damaged, was written in a format version this build cannot read, or
 *  uses a different fixed-point format (SR_FIXED_SHIFT). It also fails if the pack refers outside
 *  itself. Every array, index and reference is checked, so drawing cannot read out of bounds from
 *  a successfully loaded pack. A pack also fails to load if its prefab or scene violates the
 *  requirements of sr_3d_scene.h, such as listing a parent after its child. Unknown asset types
 *  are skipped.
 *  @param data         the pack's bytes, 4-byte aligned, as a mapped file and a block from an
 *                      allocator are.
 *  @param size         how many bytes it has.
 *  @param args         the allocator and the optional arguments (sr_assets_load_args_t).
 *  @return the pack, or NULL if it doesn't load or the block can't be allocated.
 */
sr_assets_t* sr_assets_load_with_args(const void* data, uint32_t size, sr_assets_load_args_t args);

/**
 *  Loads a pack: sr_assets_load_with_args() with the allocator last, then any optional arguments
 *  by name (sr_assets_load_args_t). In C++, which needs C++20, they go in the order they are
 *  declared.
 *  @code
 *  sr_assets_t* forest = sr_assets_load(file.data, file.size, allocator);
 *
 *  sr_assets_error_t error;
 *  sr_assets_t* cave = sr_assets_load(file.data, file.size, allocator, .error = &error);
 *  if (cave == NULL)
 *  {
 *      char text[160];
 *      sr_assets_error_text(&error, text, sizeof(text));   // mesh 3 "fence": more than 256 colors (300)
 *  }
 *  @endcode
 */
#define sr_assets_load(data, size, ...) \
    sr_assets_load_with_args(data, size, SR_ARGS(sr_assets_load_args_t){ .allocator = __VA_ARGS__ })

/**
 *  Writes an error as one line of text, with no newline, for a log or a tool's output. The text
 *  names the asset by its index and its name, or by its id if the pack doesn't store the name.
 *  @param error        the error, from sr_assets_load(). The pack's bytes must still be valid.
 *  @param[out] text    receives the text, null-terminated and cut to fit.
 *  @param size         the size of text in bytes, at least 1.
 */
void sr_assets_error_text(const sr_assets_error_t* error, char* text, size_t size);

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
 *  Returns how many named assets of a type a pack holds. Use it with sr_assets_at() to list a
 *  pack's contents, for example in a viewer or a tool. Assets without a name, which are reached
 *  only through other assets, are not counted.
 *  @param assets   the pack.
 *  @param type     the asset type.
 *  @return the number of named assets, or 0 if the pack has none of that type or this build does
 *          not know the type.
 */
uint32_t sr_assets_count(const sr_assets_t* assets, sr_assets_type_t type);

/**
 *  Returns the named asset at an index among the assets of its type. The assets are in order of
 *  increasing id.
 *  @code
 *  for (uint32_t i = 0; i < sr_assets_count(forest, SR_ASSETS_TYPE_PREFAB); ++i)
 *  {
 *      uint32_t id;
 *      const sr_3d_prefab_t* prefab = (const sr_3d_prefab_t*)sr_assets_at(forest, SR_ASSETS_TYPE_PREFAB, i, &id);
 *  }
 *  @endcode
 *  @param assets   the pack.
 *  @param type     the asset type. The asset is the struct that sr_assets_type_t names for it.
 *  @param index    the asset's index, less than sr_assets_count().
 *  @param[out] id  optional. Receives the asset's id. Pass NULL if it isn't needed. It is not
 *                  changed when the function returns NULL.
 *  @return the asset, as sr_assets_get() returns it, or NULL if index is not less than
 *          sr_assets_count().
 */
const void* sr_assets_at(const sr_assets_t* assets, sr_assets_type_t type, uint32_t index, uint32_t* id);

/**
 *  An asset's id: the 32-bit FNV-1a hash of its name. The exporter writes the same values as
 *  constants, and refuses names of one type whose ids are the same.
 *  @param name the name, nul terminated: its bytes, so UTF-8 names hash as written.
 *  @return the id.
 */
uint32_t sr_assets_hash(const char* name);

/**
 *  Returns the name that an id was made from by sr_assets_hash(). A pack holds names only if it
 *  was written with them (sr_assets_write_args_t::names). It then has a name for each of its
 *  assets and for any other ids it was written with, such as node ids. Viewers and tools use the
 *  names; games find assets by id and don't need them.
 *  @code
 *  const char* name = sr_assets_name(forest, node->id);   // "fence_gate", or NULL
 *  @endcode
 *  @param assets   the pack.
 *  @param id       the id to look up.
 *  @return the null-terminated name, valid until sr_assets_unload(), or NULL if the pack has no
 *          names or no name for this id.
 */
const char* sr_assets_name(const sr_assets_t* assets, uint32_t id);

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
 *  Writes a pack from the supplied assets and the assets they reference. For example, a mesh
 *  includes its submeshes, materials, textures, skin and clips; a sprite includes its sheet and
 *  image; a font includes its glyphs and image; a prefab includes its animations and the objects
 *  held by its nodes; and a scene includes its environment and background image. Referenced assets
 *  that have no entry of their own are included without a name and can be reached through the
 *  assets that reference them. A clip entry can name one of a written mesh's clips or a standalone
 *  clip. Pixmaps are converted to SR_PIXEL_RGB565_SWAPPED. Alpha pixmaps are converted too, with
 *  their alpha preserved. Mipmaps are written with their image. In an SR_PIXEL_XRGB8888 build,
 *  each colour channel loses its low bits.
 *
 *  Prefabs and scenes are written as they are and checked as the pack loads. One that breaks what
 *  sr_3d_scene.h asks makes a pack that sr_assets_load() refuses.
 *  @param entries      the assets, each of its type and name once. Layers are from -63 to 63.
 *  @param count        how many there are.
 *  @param allocator    the allocator the pack comes from, and the memory used while writing.
 *  @param[out] pack    the pack, which the caller frees through the allocator; NULL on failure.
 *  @param[out] size    its size in bytes; 0 on failure.
 *  @return false if two entries of a type have the same id, or memory runs out.
 */
bool sr_assets_write(const sr_assets_entry_t* entries, uint32_t count, sr_allocator_t allocator, void** pack, uint32_t* size);

/** Optional arguments for sr_assets_write_with_args(). */
typedef struct
{
    bool names;                     ///< True to store the names of the pack's ids for sr_assets_name(): each entry's name and the names in extra_names. The default, false, stores no names.
    const char* const* extra_names; ///< More names to store, for ids that are not entries' ids, such as node ids. Each is stored under its sr_assets_hash(). NULL for none.
    uint32_t extra_names_count;     ///< The number of names in extra_names.
} sr_assets_write_args_t;

/**
 *  Writes a pack as sr_assets_write() does, with the options in args. A name that appears more
 *  than once, for example in entries of different types or in extra_names as well, is stored once.
 *  @param entries      the assets, as for sr_assets_write().
 *  @param count        the number of entries.
 *  @param allocator    the allocator for the pack and for the memory used while writing.
 *  @param[out] pack    receives the pack, which the caller frees through the allocator, or NULL
 *                      on failure.
 *  @param[out] size    receives the pack's size in bytes, or 0 on failure.
 *  @param args         the options.
 *  @return false if sr_assets_write() would fail, or if two different names have the same hash.
 */
bool sr_assets_write_with_args(const sr_assets_entry_t* entries, uint32_t count, sr_allocator_t allocator, void** pack, uint32_t* size,
    sr_assets_write_args_t args);

#endif // SR_ASSETS_WRITER

#ifdef  __cplusplus
}
#endif

#endif // SR_ASSETS_H_

// Compiled once in the file that defines SR_ASSETS_IMPLEMENTATION, however many of its
// includes reach this header.
#if defined(SR_ASSETS_IMPLEMENTATION) && !defined(SR_ASSETS_IMPLEMENTED_)
#define SR_ASSETS_IMPLEMENTED_

#include <stdio.h>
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
    uint16_t mipmaps_count;     // How many levels of mipmaps follow a pixmap's or an alpha pixmap's rows, laid out as sr_pixmap_create_with_args() says: 0 for none. With any, the width and height are powers of two and the pitch is exactly a row's. Loaders from before it don't read it, and draw without them.
    uint32_t pixels_offset;     // Where its pixels are: pitch * height bytes, or (pitch * height + 7) / 8 for SR_ASSETS_TEXTURE_BITMAP_MSB, then its mipmaps'.
} sr_assets_file_texture_t;

// A sprite sheet: sr_sprite_sheet_t, its image a texture.
typedef struct
{
    uint32_t texture;           // Its texture's index.
    int16_t x;                  // sr_sprite_sheet_t::x. With a table, SR_ASSETS_SHEET_X_TABLE.
    int16_t y;                  // sr_sprite_sheet_t::y.
    int16_t w;                  // sr_sprite_sheet_t::w.
    int16_t h;                  // sr_sprite_sheet_t::h.
    int16_t stride_x;           // sr_sprite_sheet_t::stride_x.
    int16_t stride_y;           // sr_sprite_sheet_t::stride_y.
    uint16_t columns;           // sr_sprite_sheet_t::columns.
    uint16_t count;             // sr_sprite_sheet_t::count.
    uint32_t frames_offset;     // sr_sprite_sheet_t::frames: a table of count sr_sprite_frame_t, or 0 for the grid. Older packs' records end before it (SR_ASSETS_SHEET_SIZE_NO_FRAMES).
} sr_assets_file_sheet_t;

// The size of a sheet's record in packs from before it had a table.
#define SR_ASSETS_SHEET_SIZE_NO_FRAMES 20
// sr_assets_file_sheet_t::x of a sheet with a table, whose x isn't read. Builds from before tables
// refuse a sheet left of its image, where they would otherwise draw the wrong pixels as a grid.
#define SR_ASSETS_SHEET_X_TABLE (-1)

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
    int32_t emissive[3];            // sr_3d_material_t::emissive: red, green and blue. In older packs the scene's ambient light is baked into it.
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
    int32_t texcoord_scale[2];      // sr_3d_material_t::texcoord_scale. Older packs' records end before it (SR_ASSETS_MATERIAL_SIZE_NO_TEXCOORDS).
    int32_t texcoord_offset[2];     // sr_3d_material_t::texcoord_offset. Drawing takes any scale and offset: the texels it reads are clamped to the texture or repeated.
} sr_assets_file_material_t;

// The size of a material's record in packs from before it scaled and offset texture coordinates.
#define SR_ASSETS_MATERIAL_SIZE_NO_TEXCOORDS 64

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

// A prefab: sr_3d_prefab_t. Its nodes, cameras and lights are the library's structs, read in place,
// so a change to one is a new version. The meshes and sprites are indices in their sections, for
// the loader to make the prefab's tables of pointers from.
typedef struct
{
    uint32_t nodes_offset;          // sr_3d_prefab_t::nodes: nodes_count sr_3d_node_t.
    uint32_t meshes_offset;         // sr_3d_prefab_t::meshes: meshes_count uint32_t, each a mesh's index.
    uint32_t sprites_offset;        // sr_3d_prefab_t::sprites: sprites_count uint32_t, each a sprite's index.
    uint32_t cameras_offset;        // sr_3d_prefab_t::cameras: cameras_count sr_3d_node_camera_t.
    uint32_t lights_offset;         // sr_3d_prefab_t::lights: lights_count sr_3d_node_light_t.
    uint32_t animations_offset;     // sr_3d_prefab_t::animations: animations_count sr_assets_file_animation_t.
    uint16_t nodes_count;           // sr_3d_prefab_t::nodes_count.
    uint16_t meshes_count;          // sr_3d_prefab_t::meshes_count.
    uint16_t sprites_count;         // sr_3d_prefab_t::sprites_count.
    uint16_t cameras_count;         // sr_3d_prefab_t::cameras_count.
    uint16_t lights_count;          // sr_3d_prefab_t::lights_count.
    uint16_t animations_count;      // sr_3d_prefab_t::animations_count.
    uint32_t particles_offset;      // sr_3d_prefab_t::particles: particles_count sr_assets_file_particles_t. Older packs' records end before it (SR_ASSETS_PREFAB_SIZE_NO_PARTICLES).
    uint16_t particles_count;       // sr_3d_prefab_t::particles_count.
    uint16_t reserved;              // 0.
} sr_assets_file_prefab_t;

// The size of a prefab's record in packs written before particles.
#define SR_ASSETS_PREFAB_SIZE_NO_PARTICLES 36

// A prefab's particles: sr_3d_node_particles_t, with its emitter's fields, its sprite an index.
typedef struct
{
    uint32_t sprite;                    // sr_3d_particles_emitter_t::sprite: its index in the sprites' section.
    int32_t rate;                       // sr_3d_particles_emitter_t::rate.
    int32_t lifetime;                   // sr_3d_particles_emitter_t::lifetime.
    int32_t lifetime_variation;         // sr_3d_particles_emitter_t::lifetime_variation.
    int32_t position_variation[3];      // sr_3d_particles_emitter_t::position_variation.
    int32_t velocity[3];                // sr_3d_particles_emitter_t::velocity.
    int32_t velocity_variation[3];      // sr_3d_particles_emitter_t::velocity_variation.
    int32_t acceleration[3];            // sr_3d_particles_emitter_t::acceleration.
    int32_t scale_birth;                // sr_3d_particles_emitter_t::scale_birth.
    int32_t scale_death;                // sr_3d_particles_emitter_t::scale_death.
    int32_t scale_variation;            // sr_3d_particles_emitter_t::scale_variation.
    uint16_t capacity;                  // sr_3d_node_particles_t::capacity.
    uint16_t burst;                     // sr_3d_node_particles_t::burst.
    uint8_t fade_birth;                 // sr_3d_particles_emitter_t::fade_birth.
    uint8_t fade_death;                 // sr_3d_particles_emitter_t::fade_death.
    uint8_t flags;                      // sr_3d_particles_emitter_t::flags.
    uint8_t reserved[13];               // 0.
} sr_assets_file_particles_t;

// A prefab's animation: sr_3d_prefab_animation_t.
typedef struct
{
    uint32_t channels_offset;       // sr_3d_prefab_animation_t::channels, read in place: channels_count sr_3d_node_channel_t.
    uint32_t frames_offset;         // sr_3d_prefab_animation_t::frames: frames_count * values_count int32_t.
    uint32_t first_clip;            // sr_3d_prefab_animation_t::clips: its first clip's index in the clips' section.
    uint16_t channels_count;        // sr_3d_prefab_animation_t::channels_count.
    uint16_t values_count;          // sr_3d_prefab_animation_t::values_count.
    uint16_t frames_count;          // sr_3d_prefab_animation_t::frames_count.
    uint16_t clips_count;           // sr_3d_prefab_animation_t::clips_count: they follow one another from first_clip. 0 with no channels for those of the mesh whose skin it poses.
    uint16_t node;                  // sr_3d_prefab_animation_t::node.
    uint16_t reserved;              // 0.
} sr_assets_file_animation_t;

// A scene: sr_3d_scene_t, with its fog, read in place.
typedef struct
{
    uint32_t environment;           // Its environment's index among the prefabs, or SR_ASSETS_NONE for an empty one.
    uint32_t background_texture;    // Its background image's index, or SR_ASSETS_NONE.
    sr_3d_fog_t fog;                // sr_3d_scene_t::fog. Its far_distance is 0 for no fog.
    uint16_t camera;                // sr_3d_scene_t::camera.
    uint8_t clear;                  // sr_3d_scene_t::clear.
    uint8_t background_color[3];    // sr_3d_scene_t::background_color.
    uint8_t reserved[2];            // 0.
} sr_assets_file_scene_t;

// A name, in the names section (SR_ASSETS_TYPE_NAMES): its records are these, in increasing order
// of hash, each hash once, and its ids_count and ids_offset are 0. Packs written without names
// have no such section.
typedef struct
{
    uint32_t hash;              // sr_assets_hash() of the name.
    uint32_t offset;            // Where its bytes are: length of them, then a 0.
    uint32_t length;            // How many bytes it has, its 0 not counted.
} sr_assets_file_name_t;

// The records' sizes are the format's: a change to one is a new version, but for fields added at its
// end, which the loader reads only from sections whose records have them.
typedef char sr_assets_check_header_[sizeof(sr_assets_file_header_t) == 32 ? 1 : -1];
typedef char sr_assets_check_section_[sizeof(sr_assets_file_section_t) == 20 ? 1 : -1];
typedef char sr_assets_check_texture_[sizeof(sr_assets_file_texture_t) == 16 ? 1 : -1];
typedef char sr_assets_check_sheet_[sizeof(sr_assets_file_sheet_t) == 24 && offsetof(sr_assets_file_sheet_t, frames_offset) == SR_ASSETS_SHEET_SIZE_NO_FRAMES ? 1 : -1];
typedef char sr_assets_check_sprite_[sizeof(sr_assets_file_sprite_t) == 20 && offsetof(sr_assets_file_sprite_t, layer) == SR_ASSETS_SPRITE_SIZE_NO_LAYER ? 1 : -1];
typedef char sr_assets_check_material_[sizeof(sr_assets_file_material_t) == 80 && offsetof(sr_assets_file_material_t, texcoord_scale) == SR_ASSETS_MATERIAL_SIZE_NO_TEXCOORDS ? 1 : -1];
typedef char sr_assets_check_submesh_[sizeof(sr_assets_file_submesh_t) == 20 ? 1 : -1];
typedef char sr_assets_check_mesh_[sizeof(sr_assets_file_mesh_t) == 88 ? 1 : -1];
typedef char sr_assets_check_clip_[sizeof(sr_assets_file_clip_t) == 16 ? 1 : -1];
typedef char sr_assets_check_font_[sizeof(sr_assets_file_font_t) == 28 ? 1 : -1];
typedef char sr_assets_check_prefab_[sizeof(sr_assets_file_prefab_t) == 44 && offsetof(sr_assets_file_prefab_t, particles_offset) == SR_ASSETS_PREFAB_SIZE_NO_PARTICLES ? 1 : -1];
typedef char sr_assets_check_particles_[sizeof(sr_assets_file_particles_t) == 96 ? 1 : -1];
typedef char sr_assets_check_animation_[sizeof(sr_assets_file_animation_t) == 24 ? 1 : -1];
typedef char sr_assets_check_scene_[sizeof(sr_assets_file_scene_t) == 28 ? 1 : -1];
typedef char sr_assets_check_name_[sizeof(sr_assets_file_name_t) == 12 ? 1 : -1];
// A font's glyphs are read in place: sr_glyph_t's fields, 2 bytes each, in the order they're stored.
typedef char sr_assets_check_glyph_[sizeof(sr_glyph_t) == 14 && offsetof(sr_glyph_t, x) == 0 && offsetof(sr_glyph_t, y) == 2 &&
    offsetof(sr_glyph_t, width) == 4 && offsetof(sr_glyph_t, height) == 6 && offsetof(sr_glyph_t, x_advance) == 8 &&
    offsetof(sr_glyph_t, x_offset) == 10 && offsetof(sr_glyph_t, y_offset) == 12 ? 1 : -1];
// So is a sheet's table.
typedef char sr_assets_check_frame_[sizeof(sr_sprite_frame_t) == 12 && offsetof(sr_sprite_frame_t, x) == 0 && offsetof(sr_sprite_frame_t, y) == 2 &&
    offsetof(sr_sprite_frame_t, w) == 4 && offsetof(sr_sprite_frame_t, h) == 6 && offsetof(sr_sprite_frame_t, offset_x) == 8 &&
    offsetof(sr_sprite_frame_t, offset_y) == 10 ? 1 : -1];
// A skin's vertices are read in place, 3 bytes each.
typedef char sr_assets_check_skin_vertex_[sizeof(sr_3d_skin_vertex_t) == 3 ? 1 : -1];
// So are a prefab's nodes, cameras and lights, its animations' channels and a scene's fog.
typedef char sr_assets_check_node_[sizeof(sr_3d_node_t) == 64 && offsetof(sr_3d_node_t, placement) == 0 && offsetof(sr_3d_placement_t, position) == 0 &&
    offsetof(sr_3d_placement_t, rotation) == 12 && offsetof(sr_3d_placement_t, scale) == 28 && offsetof(sr_3d_node_t, id) == 40 && offsetof(sr_3d_node_t, scope) == 44 &&
    offsetof(sr_3d_node_t, object) == 48 && offsetof(sr_3d_node_t, parent) == 50 && offsetof(sr_3d_node_t, frame) == 52 && offsetof(sr_3d_node_t, animation) == 54 &&
    offsetof(sr_3d_node_t, bone) == 56 && offsetof(sr_3d_node_t, kind) == 57 && offsetof(sr_3d_node_t, flags) == 58 && offsetof(sr_3d_node_t, fade) == 59 ? 1 : -1];
typedef char sr_assets_check_camera_[sizeof(sr_3d_node_camera_t) == 20 && offsetof(sr_3d_node_camera_t, fovy) == 0 && offsetof(sr_3d_node_camera_t, near) == 4 &&
    offsetof(sr_3d_node_camera_t, far) == 8 && offsetof(sr_3d_node_camera_t, scope) == 12 && offsetof(sr_3d_node_camera_t, type) == 16 ? 1 : -1];
typedef char sr_assets_check_light_[sizeof(sr_3d_node_light_t) == 40 && offsetof(sr_3d_node_light_t, color) == 0 && offsetof(sr_3d_node_light_t, attenuation) == 12 &&
    offsetof(sr_3d_node_light_t, spot_angle) == 24 && offsetof(sr_3d_node_light_t, spot_exponent) == 28 && offsetof(sr_3d_node_light_t, scope) == 32 &&
    offsetof(sr_3d_node_light_t, type) == 36 ? 1 : -1];
typedef char sr_assets_check_channel_[sizeof(sr_3d_node_channel_t) == 4 && offsetof(sr_3d_node_channel_t, node) == 0 &&
    offsetof(sr_3d_node_channel_t, property) == 2 ? 1 : -1];
typedef char sr_assets_check_fog_[sizeof(sr_3d_fog_t) == 12 && offsetof(sr_3d_fog_t, color) == 0 && offsetof(sr_3d_fog_t, near_distance) == 4 &&
    offsetof(sr_3d_fog_t, far_distance) == 8 ? 1 : -1];

// The types of asset this build knows: SR_ASSETS_TYPE_SCENE is the last. The names section,
// which holds no assets, is loaded apart from them.
#define SR_ASSETS_TYPES 9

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
    const uint8_t* pack;            // The pack's bytes, which names' offsets are from.
    const uint8_t* names;           // The names section's records, or NULL for none.
    uint32_t name_record_size;
    uint32_t names_count;
};

// The structs each type makes, in the order the block holds them.
static const uint32_t sr_assets_object_sizes[SR_ASSETS_TYPES] =
{
    sizeof(sr_backbuffer_t), sizeof(sr_sprite_sheet_t), sizeof(sr_3d_sprite_t),
    sizeof(sr_3d_material_t), sizeof(sr_3d_mesh_t), sizeof(sr_3d_animation_clip_t), sizeof(sr_font_t),
    sizeof(sr_3d_prefab_t), sizeof(sr_3d_scene_t)
};

// The smallest record each type's section can have: the oldest packs'.
static const uint32_t sr_assets_smallest_record_sizes[SR_ASSETS_TYPES] =
{
    sizeof(sr_assets_file_texture_t), SR_ASSETS_SHEET_SIZE_NO_FRAMES, SR_ASSETS_SPRITE_SIZE_NO_LAYER,
    SR_ASSETS_MATERIAL_SIZE_NO_TEXCOORDS, sizeof(sr_assets_file_mesh_t), sizeof(sr_assets_file_clip_t), sizeof(sr_assets_file_font_t),
    SR_ASSETS_PREFAB_SIZE_NO_PARTICLES, sizeof(sr_assets_file_scene_t)
};

uint32_t sr_assets_hash(const char* name)
{
    return sr_hash_string(name);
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

// Notes why the asset or section being checked is refused, for the check to return: always false.
// sr_assets_make() and the directory's loop have set which it is. The reason is a noun phrase of what
// is wrong, and doesn't depend on a value of 0 being shown.
static bool sr_assets_refuse(sr_assets_error_t* error, const char* reason, int32_t value)
{
    error->kind = SR_ASSETS_ERROR_INVALID;
    error->reason = reason;
    error->value = value;
    return false;
}

// Notes which part of the asset was refused, once its check has returned false: always false.
static bool sr_assets_refuse_part(sr_assets_error_t* error, const char* part, uint32_t index)
{
    error->part = part;
    error->part_index = index;
    return false;
}

// Whether an array of count elements of element_size bytes at offset lies in the pack, and is
// aligned for them: sets *array to it, or to NULL for offset 0, which only count 0 may have
// unless optional. The reason is for one that doesn't: SR_ASSETS_OUTSIDE().
#define SR_ASSETS_OUTSIDE(what) what " outside the pack or misaligned"
static bool sr_assets_array(const sr_assets_pack_t* pack, uint32_t offset, uint64_t count, uint32_t element_size, uint32_t alignment, bool optional, const void** array,
    sr_assets_error_t* error, const char* reason)
{
    *array = NULL;
    if (offset == 0) { return optional || count == 0 || sr_assets_refuse(error, reason, 0); }
    const uint64_t bytes = count * element_size;
    if ((offset & (alignment - 1u)) != 0 || (uint64_t)offset + bytes > pack->size) { return sr_assets_refuse(error, reason, (int32_t)offset); }
    *array = pack->data + offset;
    return true;
}

// The record index of a type's section, or NULL if index is out of range.
static const void* sr_assets_record(const sr_assets_section_t* section, uint32_t index)
{
    return index < section->count ? section->records + (size_t)index * section->record_size : NULL;
}

// Whether every index in an array of count bytes or uint16_t is under limit.
static bool sr_assets_indices_u8(const uint8_t* indices, uint32_t count, uint32_t limit, sr_assets_error_t* error, const char* reason)
{
    for (uint32_t i = 0; i < count; ++i) { if (indices[i] >= limit) { return sr_assets_refuse(error, reason, indices[i]); } }
    return true;
}

static bool sr_assets_indices_u16(const uint16_t* indices, uint32_t count, uint32_t limit, sr_assets_error_t* error, const char* reason)
{
    for (uint32_t i = 0; i < count; ++i) { if (indices[i] >= limit) { return sr_assets_refuse(error, reason, indices[i]); } }
    return true;
}

// How many texels the first count levels of an image's mipmaps have between them, those past the
// last, 1 by 1, left out.
static uint32_t sr_assets_mipmaps_texels(uint32_t width, uint32_t height, uint32_t count)
{
    uint32_t texels = 0;
    for (uint32_t i = 0; i < count && (width > 1 || height > 1); ++i)
    {
        width = width > 1 ? width / 2 : 1;
        height = height > 1 ? height / 2 : 1;
        texels += width * height;
    }
    return texels;
}

#if !defined(SR_PIXEL_RGB565_SWAPPED)
// The bytes a texture of a record converts into in builds other than SR_PIXEL_RGB565_SWAPPED's: a
// multiple of 4, so that every alpha pixmap's texels stay aligned.
static uint64_t sr_assets_converted_size(const sr_assets_file_texture_t* record)
{
    const uint64_t texels = (uint64_t)record->width * record->height + sr_assets_mipmaps_texels(record->width, record->height, record->mipmaps_count);
    switch (record->kind)
    {
    case SR_ASSETS_TEXTURE_PIXMAP: return (texels * sizeof(sr_pixel_t) + 3u) & ~(uint64_t)3u;
    case SR_ASSETS_TEXTURE_ALPHA: return texels * sizeof(sr_alpha_texel_t);
    default: return 0;
    }
}
#endif

static bool sr_assets_load_texture(const sr_assets_pack_t* pack, const sr_assets_file_texture_t* record, sr_backbuffer_t* texture, uint8_t** converted, sr_assets_error_t* error)
{
    const uint32_t width = record->width;
    const uint32_t height = record->height;
    const uint32_t pitch = record->pitch;
    if (width == 0 || height == 0) { return sr_assets_refuse(error, "a width or height of 0", 0); }
    const uint32_t mipmaps_count = record->mipmaps_count;
    const uint32_t mipmaps_texels = sr_assets_mipmaps_texels(width, height, mipmaps_count);
    if (mipmaps_count != 0)
    {
        const bool alpha = record->kind == SR_ASSETS_TEXTURE_ALPHA;
        if (!alpha && record->kind != SR_ASSETS_TEXTURE_PIXMAP) { return sr_assets_refuse(error, "mipmaps of a texture that isn't a pixmap", (int32_t)mipmaps_count); }
        if ((width & (width - 1u)) != 0 || (height & (height - 1u)) != 0) { return sr_assets_refuse(error, "mipmaps of a texture whose size isn't powers of two", (int32_t)mipmaps_count); }
        if (mipmaps_count > 15u || ((width | height) >> mipmaps_count) == 0) { return sr_assets_refuse(error, "more mipmaps than its size has", (int32_t)mipmaps_count); }
        if (pitch != width * (alpha ? 4u : 2u)) { return sr_assets_refuse(error, "mipmaps of a texture whose rows are apart", (int32_t)pitch); }
    }
    const void* pixels;
    sr_backbuffer_type_t type;
    switch (record->kind)
    {
    case SR_ASSETS_TEXTURE_PIXMAP:
        if (pitch < width * 2u) { return sr_assets_refuse(error, "a pitch shorter than a row", (int32_t)pitch); }
        if (!sr_assets_array(pack, record->pixels_offset, (uint64_t)pitch * height + (uint64_t)mipmaps_texels * 2u, 1, 2, false, &pixels, error, SR_ASSETS_OUTSIDE("pixels"))) { return false; }
        type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external);
        if ((record->flags & SR_ASSETS_TEXTURE_KEYED) != 0) { type = (sr_backbuffer_type_t)(type | sr_backbuffer_type_keyed); }
        break;
    case SR_ASSETS_TEXTURE_ALPHA:
        if (pitch < width * 4u || (pitch & 3u) != 0) { return sr_assets_refuse(error, "a pitch shorter than a row, or not a multiple of 4", (int32_t)pitch); }
        if (record->flags != 0) { return sr_assets_refuse(error, "flags that an alpha pixmap can't have", (int32_t)record->flags); }
        if (!sr_assets_array(pack, record->pixels_offset, (uint64_t)pitch * height + (uint64_t)mipmaps_texels * 4u, 1, 4, false, &pixels, error, SR_ASSETS_OUTSIDE("pixels"))) { return false; }
        type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external);
        break;
    case SR_ASSETS_TEXTURE_BITMAP:
        if (pitch < (width + 7u) / 8u) { return sr_assets_refuse(error, "a pitch shorter than a row", (int32_t)pitch); }
        if (!sr_assets_array(pack, record->pixels_offset, (uint64_t)pitch * height, 1, 1, false, &pixels, error, SR_ASSETS_OUTSIDE("pixels"))) { return false; }
        type = (sr_backbuffer_type_t)(sr_backbuffer_type_bitmap | sr_backbuffer_type_external);
        break;
    case SR_ASSETS_TEXTURE_BITMAP_MSB:
        if (pitch < width) { return sr_assets_refuse(error, "a pitch shorter than a row", (int32_t)pitch); }
        if (!sr_assets_array(pack, record->pixels_offset, ((uint64_t)pitch * height + 7u) / 8u, 1, 1, false, &pixels, error, SR_ASSETS_OUTSIDE("pixels"))) { return false; }
        type = (sr_backbuffer_type_t)(sr_backbuffer_type_bitmap | sr_backbuffer_type_bitmap_msb | sr_backbuffer_type_external);
        break;
    default:
        return sr_assets_refuse(error, "an unknown kind", record->kind);
    }
    texture->buffer = (uint8_t*)pixels;
    texture->width = (uint16_t)width;
    texture->height = (uint16_t)height;
    texture->pitch = (uint16_t)pitch;
    texture->scissor_x1 = (int16_t)(width - 1u);
    texture->scissor_y1 = (int16_t)(height - 1u);
    texture->type = type;
    texture->key = sr_assets_pixel(record->key);
    texture->mipmaps_count = (uint8_t)mipmaps_count;
    // Told from the texture of an unloaded pack that was at its address.
    sr_backbuffer_identify(texture);
#if !defined(SR_PIXEL_RGB565_SWAPPED)
    // Other builds read their own pixels, converted into the block: the rows, then the mipmaps', all
    // together, as if they were a last row.
    if (record->kind == SR_ASSETS_TEXTURE_PIXMAP)
    {
        sr_pixel_t* out = (sr_pixel_t*)*converted;
        for (uint32_t y = 0; y <= height; ++y)
        {
            const uint8_t* row = (const uint8_t*)pixels + (size_t)y * pitch;
            const uint32_t texels = y < height ? width : mipmaps_texels;
            for (uint32_t x = 0; x < texels; ++x)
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
        for (uint32_t y = 0; y <= height; ++y)
        {
            const uint8_t* row = (const uint8_t*)pixels + (size_t)y * pitch;
            const uint32_t texels = y < height ? width : mipmaps_texels;
            for (uint32_t x = 0; x < texels; ++x)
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

// Gives a sheet its table, each frame of which must lie inside its image and the whole frame, as
// sr_sprite_sheet_frame() asserts.
static bool sr_assets_load_frames(const sr_assets_pack_t* pack, uint32_t frames_offset, sr_sprite_sheet_t* sheet, sr_assets_error_t* error)
{
    const sr_backbuffer_t* image = sheet->image;
    const uint32_t count = sheet->count == 0 ? 1u : sheet->count;
    const void* table;
    if (sheet->w <= 0 || sheet->h <= 0) { return sr_assets_refuse(error, "a table of frames without a size", sheet->w <= 0 ? sheet->w : sheet->h); }
    if (!sr_assets_array(pack, frames_offset, count, sizeof(sr_sprite_frame_t), 2, false, &table, error, SR_ASSETS_OUTSIDE("frames"))) { return false; }
    const sr_sprite_frame_t* frames = (const sr_sprite_frame_t*)table;
    for (uint32_t i = 0; i < count; ++i)
    {
        const sr_sprite_frame_t* f = &frames[i];
        if (f->w < 0 || f->h < 0 || f->x < 0 || f->y < 0 || (int32_t)f->x + f->w > image->width || (int32_t)f->y + f->h > image->height)
        {
            sr_assets_refuse(error, "a frame outside its texture", 0);
            return sr_assets_refuse_part(error, "frame", i);
        }
        if (f->offset_x < 0 || f->offset_y < 0 || (int32_t)f->offset_x + f->w > sheet->w || (int32_t)f->offset_y + f->h > sheet->h)
        {
            sr_assets_refuse(error, "a frame's pixels outside its sheet's size", 0);
            return sr_assets_refuse_part(error, "frame", i);
        }
    }
    sheet->x = 0;
    sheet->frames = frames;
    return true;
}

// Makes a font, its image one of the textures. Every glyph that draws must lie in its image, as
// sr_draw_text() reads it: a pixmap or bitmap glyph's rectangle in the texture, within the
// 16-bit scissor it is drawn through, or a concat bitmap glyph's bytes in the bits.
static bool sr_assets_load_font(const sr_assets_pack_t* pack, const sr_assets_t* assets, const sr_assets_file_font_t* record, sr_font_t* font, sr_assets_error_t* error)
{
    const uint32_t first = record->first;
    const uint32_t last = record->last;
    const void* glyphs;
    if (first > ' ' || last < ' ' || last > 255) { return sr_assets_refuse(error, "characters without the space, or past 255", (int32_t)last); }
    if (!sr_assets_array(pack, record->glyphs_offset, last - first + 1u, sizeof(sr_glyph_t), 2, false, &glyphs, error, SR_ASSETS_OUTSIDE("glyphs"))) { return false; }
    const sr_assets_section_t* textures = &assets->sections[SR_ASSETS_TYPE_TEXTURE];
    const sr_backbuffer_t* image = NULL;
    const void* bits = NULL;
    switch (record->format)
    {
    case sr_font_pixmap:
    case sr_font_bitmap:
    {
        if (record->texture >= textures->count) { return sr_assets_refuse(error, "a texture that isn't in the pack", (int32_t)record->texture); }
        image = (const sr_backbuffer_t*)textures->objects + record->texture;
        const bool pixmap = (image->type & sr_backbuffer_type_pixmap) != 0 && (image->type & sr_backbuffer_type_alpha) == 0;
        const bool bitmap_lsb = (image->type & sr_backbuffer_type_bitmap) != 0 && (image->type & sr_backbuffer_type_bitmap_msb) == 0;
        if (record->format == sr_font_pixmap ? !pixmap : !bitmap_lsb) { return sr_assets_refuse(error, "a texture that isn't of the font's format", (int32_t)record->texture); }
        break;
    }
    case sr_font_concat_bitmaps:
        if (!sr_assets_array(pack, record->bits_offset, record->bits_size, 1, 1, false, &bits, error, SR_ASSETS_OUTSIDE("bitmaps"))) { return false; }
        if (bits == NULL) { return sr_assets_refuse(error, "no bitmaps", 0); }
        break;
    default:
        return sr_assets_refuse(error, "an unknown format", record->format);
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
            if (x + width > image->width || y + height > image->height || x + width > (uint32_t)INT16_MAX + 1u || y + height > (uint32_t)INT16_MAX + 1u)
            {
                sr_assets_refuse(error, "a rectangle outside the font's texture", 0);
                return sr_assets_refuse_part(error, "glyph", i);
            }
        }
        else if (y != 0 || x + (width * height + 7u) / 8u > record->bits_size)
        {
            sr_assets_refuse(error, "bits past the font's bitmaps", 0);
            return sr_assets_refuse_part(error, "glyph", i);
        }
    }
    *font = (sr_font_t){ .data = image != NULL ? (void*)image : (void*)bits, .glyphs = (sr_glyph_t*)glyph, .first = (uint16_t)first,
        .last = (uint16_t)last, .y_advance = record->y_advance, .baseline = record->baseline, .format = (sr_font_data_format_t)record->format };
    // Told from the font of an unloaded pack that was at its address.
    sr_font_identify(font);
    return true;
}

static bool sr_assets_load_submesh(const sr_assets_pack_t* pack, const sr_assets_t* assets, const sr_assets_file_submesh_t* record, const sr_3d_mesh_t* mesh, sr_3d_submesh_t* submesh,
    sr_assets_error_t* error)
{
    const void* strips;
    const void* lengths;
    const void* colors;
    if (!sr_assets_array(pack, record->strips_offset, record->strips_count, 2, 2, false, &strips, error, SR_ASSETS_OUTSIDE("strips")) ||
        !sr_assets_array(pack, record->strip_lengths_offset, record->strip_lengths_count, 2, 2, false, &lengths, error, SR_ASSETS_OUTSIDE("strips' lengths")) ||
        !sr_assets_indices_u16((const uint16_t*)strips, record->strips_count, mesh->vertices_count, error, "a strip with a vertex that the mesh doesn't have"))
    {
        return false;
    }
    // Every strip makes a triangle at least, and the strips fill strips.
    uint32_t total = 0;
    for (uint32_t i = 0; i < record->strip_lengths_count; ++i)
    {
        const uint32_t length = ((const uint16_t*)lengths)[i];
        if (length < 3) { return sr_assets_refuse(error, "a strip of fewer than 3 vertices", (int32_t)length); }
        total += length;
    }
    if (total != record->strips_count) { return sr_assets_refuse(error, "strips' lengths that don't add up to its strips", (int32_t)total); }
    const uint32_t triangles = total - 2u * record->strip_lengths_count;
    if (!sr_assets_array(pack, record->triangle_colors_offset, triangles, 1, 1, true, &colors, error, SR_ASSETS_OUTSIDE("triangles' colors")) ||
        (colors != NULL && !sr_assets_indices_u8((const uint8_t*)colors, triangles, mesh->colors_count, error, "a triangle with a color that the mesh doesn't have")))
    {
        return false;
    }
    const sr_assets_section_t* materials = &assets->sections[SR_ASSETS_TYPE_MATERIAL];
    if (record->material != SR_ASSETS_NONE && record->material >= materials->count) { return sr_assets_refuse(error, "a material that isn't in the pack", (int32_t)record->material); }
    submesh->strips = (const uint16_t*)strips;
    submesh->strips_count = record->strips_count;
    submesh->strip_lengths = (const uint16_t*)lengths;
    submesh->strip_lengths_count = record->strip_lengths_count;
    submesh->triangle_colors = (const uint8_t*)colors;
    submesh->material = record->material == SR_ASSETS_NONE ? NULL : (const sr_3d_material_t*)(materials->objects + (size_t)record->material * materials->object_size);
    return true;
}

// A clips_count run of the clips' section, each clip's frames among the frames_count there are: sets
// *clips to it, or to NULL for none.
static bool sr_assets_clips(const sr_assets_t* assets, uint32_t first_clip, uint32_t clips_count, uint32_t frames_count, const sr_3d_animation_clip_t** clips, sr_assets_error_t* error)
{
    *clips = NULL;
    if (clips_count == 0) { return true; }
    const sr_assets_section_t* section = &assets->sections[SR_ASSETS_TYPE_CLIP];
    if ((uint64_t)first_clip + clips_count > section->count) { return sr_assets_refuse(error, "clips that aren't in the pack", (int32_t)first_clip); }
    const sr_3d_animation_clip_t* clip = (const sr_3d_animation_clip_t*)section->objects + first_clip;
    for (uint32_t i = 0; i < clips_count; ++i)
    {
        if ((uint32_t)clip[i].first_frame + clip[i].frames_count > frames_count) { return sr_assets_refuse(error, "a clip that plays key frames past the last", (int32_t)(first_clip + i)); }
    }
    *clips = clip;
    return true;
}

static bool sr_assets_load_mesh(const sr_assets_pack_t* pack, const sr_assets_t* assets, const sr_assets_file_mesh_t* record, sr_3d_mesh_t* mesh, sr_3d_submesh_t** submeshes, sr_3d_skin_t** skins,
    sr_assets_error_t* error)
{
    const uint32_t vertices = record->vertices_count;
    const void* positions;
    const void* normals;
    const void* texcoords;
    const void* colors;
    const void* vertex_colors;
    const void* submesh_records;
    if (record->positions_range_log2 < -16 || record->positions_range_log2 > 15)
    {
        return sr_assets_refuse(error, "a positions' range that isn't from 2^-16 to 2^15", record->positions_range_log2);
    }
    if (record->colors_count > 256) { return sr_assets_refuse(error, "more than 256 colors", (int32_t)record->colors_count); }
    if (record->submeshes_count > SR_3D_MESH_MAX_SUBMESHES) { return sr_assets_refuse(error, "more submeshes than SR_3D_MESH_MAX_SUBMESHES", (int32_t)record->submeshes_count); }
    if (!sr_assets_array(pack, record->positions_offset, vertices * 3u, 2, 2, false, &positions, error, SR_ASSETS_OUTSIDE("positions")) ||
        !sr_assets_array(pack, record->normals_offset, vertices * 3u, 1, 1, true, &normals, error, SR_ASSETS_OUTSIDE("normals")) ||
        !sr_assets_array(pack, record->texcoords0_offset, vertices * 2u, 2, 2, true, &texcoords, error, SR_ASSETS_OUTSIDE("texture coordinates")) ||
        !sr_assets_array(pack, record->colors_offset, record->colors_count * 4u, 1, 1, true, &colors, error, SR_ASSETS_OUTSIDE("colors")) ||
        !sr_assets_array(pack, record->vertex_colors_offset, vertices, 1, 1, true, &vertex_colors, error, SR_ASSETS_OUTSIDE("vertices' colors")) ||
        !sr_assets_array(pack, record->submeshes_offset, record->submeshes_count, sizeof(sr_assets_file_submesh_t), 4, false, &submesh_records, error, SR_ASSETS_OUTSIDE("submeshes")))
    {
        return false;
    }
    const uint32_t colors_count = colors == NULL ? 0 : record->colors_count;
    if (vertex_colors != NULL && !sr_assets_indices_u8((const uint8_t*)vertex_colors, vertices, colors_count, error, "a vertex with a color that the mesh doesn't have")) { return false; }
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
        if (!sr_assets_load_submesh(pack, assets, (const sr_assets_file_submesh_t*)submesh_records + i, mesh, &submesh[i], error)) { return sr_assets_refuse_part(error, "submesh", i); }
    }
    mesh->submeshes = submesh;
    mesh->submeshes_count = record->submeshes_count;
    // Told from the mesh of an unloaded pack that was at its address.
    sr_3d_mesh_identify(mesh);
    *submeshes = submesh + record->submeshes_count;

    if (record->skin_vertices_offset != 0)
    {
        const uint32_t bones = record->skin_bones_count;
        const void* skin_vertices;
        const void* frames;
        if (bones == 0 || record->skin_frames_count == 0) { return sr_assets_refuse(error, "a skin with no bones or no key frames", 0); }
        if (record->skin_rigid_count > vertices) { return sr_assets_refuse(error, "a skin with more rigid vertices than the mesh's", (int32_t)record->skin_rigid_count); }
        if (!sr_assets_array(pack, record->skin_vertices_offset, vertices, sizeof(sr_3d_skin_vertex_t), 1, false, &skin_vertices, error, SR_ASSETS_OUTSIDE("a skin's vertices")) ||
            !sr_assets_array(pack, record->skin_frames_offset, (uint64_t)record->skin_frames_count * bones * SR_3D_SKIN_BONE_SIZE, 2, 2, false, &frames, error, SR_ASSETS_OUTSIDE("a skin's key frames")))
        {
            return false;
        }
        const sr_3d_skin_vertex_t* skin_vertex = (const sr_3d_skin_vertex_t*)skin_vertices;
        for (uint32_t i = 0; i < vertices; ++i)
        {
            if (skin_vertex[i].bones[0] >= bones || (i >= record->skin_rigid_count && skin_vertex[i].weight != 0 && skin_vertex[i].bones[1] >= bones))
            {
                sr_assets_refuse(error, "a bone that the skin doesn't have", 0);
                return sr_assets_refuse_part(error, "vertex", i);
            }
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
    if (!sr_assets_clips(assets, record->first_clip, record->clips_count, mesh->skin != NULL ? mesh->skin->frames_count : 0u, &mesh->clips, error)) { return false; }
    mesh->clips_count = record->clips_count;
    return true;
}

// Whether a layer is in sr_3d_material_t::layer's range.
static bool sr_assets_layer_fits(int32_t layer)
{
    return layer >= -63 && layer <= 63;
}

// Whether a rotation's length is 1, to within about 6%: far from it, turning by it overflows.
static bool sr_assets_rotation_fits(int32_t x, int32_t y, int32_t z, int32_t w)
{
    // Scaled down so that the sum of four fits.
    const uint64_t length_squared = ((uint64_t)((int64_t)x * x) >> 4) + ((uint64_t)((int64_t)y * y) >> 4) + ((uint64_t)((int64_t)z * z) >> 4) + ((uint64_t)((int64_t)w * w) >> 4);
    const uint64_t one = (uint64_t)1 << (2 * SR_3D_QUATERNION_SHIFT - 4);
    return length_squared > one - one / 8u && length_squared < one + one / 8u;
}

static bool sr_assets_scale_fits(const int32_t* scale)
{
    return scale[0] != 0 && scale[1] != 0 && scale[2] != 0;
}

// Whether a sheet has a frame, as drawing a sprite asserts.
static bool sr_assets_frame_fits(const sr_sprite_sheet_t* sheet, uint32_t frame)
{
    return frame < (sheet->count == 0 ? 1u : sheet->count);
}

// Whether a camera is within what sr_3d_perspective_init() and sr_3d_orthographic_init() assert.
static bool sr_assets_camera_fits(const sr_3d_node_camera_t* camera, sr_assets_error_t* error)
{
    if (camera->type == SR_3D_PROJECTION_PERSPECTIVE)
    {
        if (camera->near < SR_FIXED_1 / 128) { return sr_assets_refuse(error, "a near plane closer than 1/128", camera->near); }
        if (camera->far <= camera->near) { return sr_assets_refuse(error, "a far plane no further than the near one", camera->far); }
        // An angle so near 0 or 180 that its half's sine or cosine is 0 has no projection.
        sr_fixed_t sina = 0;
        sr_fixed_t cosa = 0;
        if (camera->fovy > 0 && camera->fovy < SR_INT32_TO_FIXED(180)) { sr_maths_trig(camera->fovy / 2, &sina, &cosa); }
        return (sina != 0 && cosa != 0) || sr_assets_refuse(error, "a field of view that isn't between 0 and 180 degrees", camera->fovy);
    }
    if (camera->type != SR_3D_PROJECTION_ORTHOGRAPHIC) { return sr_assets_refuse(error, "an unknown projection", camera->type); }
    // The width is the height times the viewport's aspect: room for that of any from 1:32 to 32:1.
    if (camera->fovy < SR_FIXED_1 / 64 || camera->fovy > SR_FIXED_MAX / 32) { return sr_assets_refuse(error, "an orthographic height that is too small or too large", camera->fovy); }
    if (camera->near < 0) { return sr_assets_refuse(error, "a near plane behind the camera", camera->near); }
    return (int64_t)camera->far - camera->near >= SR_FIXED_1 / 64 || sr_assets_refuse(error, "a far plane less than 1/64 past the near one", camera->far);
}

// Whether a prefab's node is one that a world can hold and draw, those before it being so. The
// animation that poses its skin is checked once the prefab's are made.
static bool sr_assets_node_fits(const sr_3d_prefab_t* prefab, uint32_t index, sr_assets_error_t* error)
{
    const sr_3d_node_t* node = &prefab->nodes[index];
    const sr_3d_quaternion_t* rotation = &node->placement.rotation;
    const sr_fixed_t* scale = node->placement.scale;
    // The first stands for the instance's group, and is all 0.
    static const sr_3d_node_t unset = { { { 0 } } };
    if (index == 0) { return memcmp(node, &unset, sizeof(unset)) == 0 || sr_assets_refuse(error, "fields that aren't 0, as all of the first node's must be", 0); }
    // A scale or a rotation of all 0 is the default.
    if (node->parent >= index) { return sr_assets_refuse(error, "a parent that isn't before it", node->parent); }
    if ((scale[0] | scale[1] | scale[2]) != 0 && !sr_assets_scale_fits(scale)) { return sr_assets_refuse(error, "a scale of 0 along some axes only", 0); }
    if ((rotation->x | rotation->y | rotation->z | rotation->w) != 0 && !sr_assets_rotation_fits(rotation->x, rotation->y, rotation->z, rotation->w))
    {
        return sr_assets_refuse(error, "a rotation whose length isn't 1", 0);
    }
    if ((node->flags & SR_3D_NODE_ON_BONE) == 0 && node->bone != 0) { return sr_assets_refuse(error, "a bone without SR_3D_NODE_ON_BONE", node->bone); }
    if ((node->flags & SR_3D_NODE_ON_BONE) != 0)
    {
        if (prefab->nodes[node->parent].kind != SR_3D_NODE_KIND_MESH) { return sr_assets_refuse(error, "a bone of a parent that isn't a mesh", node->parent); }
        const sr_3d_skin_t* skin = prefab->meshes[prefab->nodes[node->parent].object]->skin;
        if (skin == NULL || node->bone >= skin->bones_count) { return sr_assets_refuse(error, "a bone that its parent's mesh doesn't have", node->bone); }
    }
    uint32_t objects_count;
    switch (node->kind)
    {
    case SR_3D_NODE_KIND_GROUP: return true;
    case SR_3D_NODE_KIND_MESH: objects_count = prefab->meshes_count; break;
    case SR_3D_NODE_KIND_SPRITE: objects_count = prefab->sprites_count; break;
    case SR_3D_NODE_KIND_CAMERA: objects_count = prefab->cameras_count; break;
    case SR_3D_NODE_KIND_LIGHT: objects_count = prefab->lights_count; break;
    case SR_3D_NODE_KIND_PARTICLES: objects_count = prefab->particles_count; break;
    default: return sr_assets_refuse(error, "an unknown kind", node->kind);
    }
    if (node->object >= objects_count) { return sr_assets_refuse(error, "an object that the prefab doesn't have", node->object); }
    return node->kind != SR_3D_NODE_KIND_SPRITE || sr_assets_frame_fits(prefab->sprites[node->object]->sheet, node->frame) ||
        sr_assets_refuse(error, "a frame that its sprite's sheet doesn't have", node->frame);
}

// How many values a channel has a key frame, by its property: SR_3D_NODE_CHANNEL_PARTICLES_SCALES is the last.
static const uint8_t sr_assets_channel_sizes[SR_3D_NODE_CHANNEL_PARTICLES_SCALES + 1] = { 3, 4, 3, 1, 1, 1, 1, 3, 3, 3, 1, 1, 2, 2, 3, 1, 2, 1, 3, 2 };

// How many particles a second an emitter can have born.
static bool sr_assets_rate_fits(int32_t rate)
{
    return rate >= 0 && rate < SR_INT32_TO_FIXED(4096);
}

// Whether an emitter is one that sr_3d_particles_advance() takes. The sum of its times is in 64 bits.
static bool sr_assets_particles_fit(const sr_assets_file_particles_t* record, sr_assets_error_t* error)
{
    if (!sr_assets_rate_fits(record->rate)) { return sr_assets_refuse(error, "a rate that isn't from 0 to under 4096", record->rate); }
    if (record->lifetime_variation < 0 || record->lifetime <= record->lifetime_variation || (int64_t)record->lifetime + record->lifetime_variation >= SR_INT32_TO_FIXED(256))
    {
        return sr_assets_refuse(error, "a lifetime that isn't over its variation and under 256 seconds with it", record->lifetime);
    }
    if (record->scale_birth < 0 || record->scale_death < 0) { return sr_assets_refuse(error, "a scale under 0", record->scale_birth < 0 ? record->scale_birth : record->scale_death); }
    if (record->scale_variation < 0 || record->scale_variation > SR_FIXED_1) { return sr_assets_refuse(error, "a variation of scale that isn't from 0 to 1", record->scale_variation); }
    return true;
}

// Whether a channel is of a node of the prefab's, and its values, values_count apart from one key
// frame to the next, are ones the node can take. The error's value is index, the channel's.
static bool sr_assets_channel_fits(const sr_3d_prefab_t* prefab, const sr_3d_node_channel_t* channel, uint32_t index, const int32_t* values, uint32_t values_count, uint32_t frames_count,
    sr_assets_error_t* error)
{
    if (channel->node == 0 || channel->node >= prefab->nodes_count) { return sr_assets_refuse(error, "a channel of a node that the prefab doesn't have", (int32_t)index); }
    const sr_3d_node_t* node = &prefab->nodes[channel->node];
    const uint32_t property = channel->property & ~(uint32_t)SR_3D_NODE_CHANNEL_STEPPED;
    if (property >= SR_3D_NODE_CHANNEL_EMISSIVE && property <= SR_3D_NODE_CHANNEL_TEXCOORD_OFFSET)
    {
        // Of a material that the node's mesh has.
        if (node->kind != SR_3D_NODE_KIND_MESH) { return sr_assets_refuse(error, "a material's channel of a node that isn't a mesh", (int32_t)index); }
        const sr_3d_mesh_t* mesh = prefab->meshes[node->object];
        if (channel->submesh >= mesh->submeshes_count || mesh->submeshes[channel->submesh].material == NULL) { return sr_assets_refuse(error, "a material's channel of a submesh that has none", (int32_t)index); }
    }
    switch (property)
    {
    case SR_3D_NODE_CHANNEL_ROTATION:
        for (uint32_t i = 0; i < frames_count; ++i)
        {
            const int32_t* q = values + (size_t)i * values_count;
            if (!sr_assets_rotation_fits(q[0], q[1], q[2], q[3])) { return sr_assets_refuse(error, "a channel with a rotation whose length isn't 1", (int32_t)index); }
        }
        return true;
    case SR_3D_NODE_CHANNEL_SCALE:
        for (uint32_t i = 0; i < frames_count; ++i) { if (!sr_assets_scale_fits(values + (size_t)i * values_count)) { return sr_assets_refuse(error, "a channel with a scale of 0", (int32_t)index); } }
        return true;
    case SR_3D_NODE_CHANNEL_FADE:
        for (uint32_t i = 0; i < frames_count; ++i) { if ((uint32_t)values[(size_t)i * values_count] > 255u) { return sr_assets_refuse(error, "a channel with a fade that isn't from 0 to 255", (int32_t)index); } }
        return true;
    case SR_3D_NODE_CHANNEL_FRAME:
        if (node->kind != SR_3D_NODE_KIND_SPRITE) { return sr_assets_refuse(error, "a frame's channel of a node that isn't a sprite", (int32_t)index); }
        for (uint32_t i = 0; i < frames_count; ++i)
        {
            if (!sr_assets_frame_fits(prefab->sprites[node->object]->sheet, (uint32_t)values[(size_t)i * values_count])) { return sr_assets_refuse(error, "a channel with a frame that its sprite's sheet doesn't have", (int32_t)index); }
        }
        return true;
    case SR_3D_NODE_CHANNEL_TEXCOORD_SCALE:
        for (uint32_t i = 0; i < frames_count; ++i)
        {
            const int32_t* scale = values + (size_t)i * values_count;
            if (scale[0] == 0 || scale[1] == 0) { return sr_assets_refuse(error, "a channel with a texture scale of 0", (int32_t)index); }
        }
        return true;
    case SR_3D_NODE_CHANNEL_LIGHT_COLOR:
        return node->kind == SR_3D_NODE_KIND_LIGHT || sr_assets_refuse(error, "a light's channel of a node that isn't a light", (int32_t)index);
    case SR_3D_NODE_CHANNEL_PARTICLES_RATE:
    case SR_3D_NODE_CHANNEL_PARTICLES_VELOCITY:
    case SR_3D_NODE_CHANNEL_PARTICLES_SCALES:
        if (node->kind != SR_3D_NODE_KIND_PARTICLES) { return sr_assets_refuse(error, "an emitter's channel of a node that isn't particles", (int32_t)index); }
        for (uint32_t i = 0; i < frames_count && property != SR_3D_NODE_CHANNEL_PARTICLES_VELOCITY; ++i)
        {
            const int32_t* value = values + (size_t)i * values_count;
            const bool fits = property == SR_3D_NODE_CHANNEL_PARTICLES_RATE ? sr_assets_rate_fits(value[0]) : value[0] >= 0 && value[1] >= 0;
            if (!fits) { return sr_assets_refuse(error, "a channel with a rate or a scale that an emitter can't have", (int32_t)index); }
        }
        return true;
    case SR_3D_NODE_CHANNEL_CAMERA_FOVY:
    case SR_3D_NODE_CHANNEL_CAMERA_PLANES:
        if (node->kind != SR_3D_NODE_KIND_CAMERA) { return sr_assets_refuse(error, "a camera's channel of a node that isn't a camera", (int32_t)index); }
        for (uint32_t i = 0; i < frames_count; ++i)
        {
            // What fits doesn't depend on the other channel, so each is checked with the camera's own.
            const int32_t* value = values + (size_t)i * values_count;
            sr_3d_node_camera_t camera = prefab->cameras[node->object];
            if (property == SR_3D_NODE_CHANNEL_CAMERA_FOVY) { camera.fovy = value[0]; }
            else
            {
                camera.near = value[0];
                camera.far = value[1];
            }
            if (!sr_assets_camera_fits(&camera, error)) { return sr_assets_refuse(error, "a channel with a field of view or planes that its camera can't have", (int32_t)index); }
        }
        return true;
    default:
        // A position can be anywhere, and any value but 0 is visible or pickable. A material's
        // other values and a light's colour aren't checked where they are their own either.
        return true;
    }
}

// Makes an animation of a prefab whose nodes are made.
static bool sr_assets_load_animation(const sr_assets_pack_t* pack, const sr_assets_t* assets, const sr_assets_file_animation_t* record, const sr_3d_prefab_t* prefab, sr_3d_prefab_animation_t* animation,
    sr_assets_error_t* error)
{
    const void* channels;
    const void* frames;
    const sr_3d_animation_clip_t* clips;
    if (record->node != 0 && record->node >= prefab->nodes_count) { return sr_assets_refuse(error, "a node that the prefab doesn't have", record->node); }
    if (!sr_assets_array(pack, record->channels_offset, record->channels_count, sizeof(sr_3d_node_channel_t), 2, false, &channels, error, SR_ASSETS_OUTSIDE("channels")) ||
        !sr_assets_array(pack, record->frames_offset, (uint64_t)record->frames_count * record->values_count, 4, 4, false, &frames, error, SR_ASSETS_OUTSIDE("key frames")) ||
        !sr_assets_clips(assets, record->first_clip, record->clips_count, record->frames_count, &clips, error))
    {
        return false;
    }
    // The channels' values fill a key frame. Each channel's are in it before they are read.
    const sr_3d_node_channel_t* channel = (const sr_3d_node_channel_t*)channels;
    uint32_t total = 0;
    for (uint32_t i = 0; i < record->channels_count; ++i)
    {
        const uint32_t property = channel[i].property & ~(uint32_t)SR_3D_NODE_CHANNEL_STEPPED;
        if (property > SR_3D_NODE_CHANNEL_PARTICLES_SCALES) { return sr_assets_refuse(error, "a channel of an unknown property", (int32_t)i); }
        const uint32_t first = total;
        total += sr_assets_channel_sizes[property];
        if (total > record->values_count) { return sr_assets_refuse(error, "a channel with values past its key frames'", (int32_t)i); }
        if (!sr_assets_channel_fits(prefab, &channel[i], i, (const int32_t*)frames + first, record->values_count, record->frames_count, error)) { return false; }
    }
    if (total != record->values_count) { return sr_assets_refuse(error, "key frames of more values than its channels'", record->values_count); }
    *animation = (sr_3d_prefab_animation_t){ .channels = channel, .frames = (const int32_t*)frames, .clips = clips, .channels_count = record->channels_count,
        .values_count = record->values_count, .frames_count = record->frames_count, .clips_count = record->clips_count, .node = record->node };
    return true;
}

// Where the next of the arrays that assets point to go in the block.
typedef struct
{
    uint8_t* converted;                         // Textures' pixels, in builds that convert them.
    sr_3d_submesh_t* submeshes;
    sr_3d_skin_t* skins;
    const sr_3d_mesh_t** meshes;                // Prefabs' tables.
    const sr_3d_sprite_t** sprites;
    sr_3d_prefab_animation_t* animations;
    sr_3d_node_particles_t* particles;
} sr_assets_arrays_t;

// How many particles a prefab's record has: none in packs written before them.
static uint32_t sr_assets_particles_count(const sr_assets_section_t* prefabs, const sr_assets_file_prefab_t* record)
{
    return prefabs->record_size > SR_ASSETS_PREFAB_SIZE_NO_PARTICLES ? record->particles_count : 0;
}

// How many clips a prefab's animation plays: its own, or with neither clips nor channels those of
// the first mesh whose skin it poses, 0 for none. That node is checked.
static uint32_t sr_assets_animation_clips_count(const sr_3d_prefab_t* prefab, uint32_t index)
{
    const sr_3d_prefab_animation_t* animation = &prefab->animations[index];
    if (animation->clips_count != 0 || animation->channels_count != 0) { return animation->clips_count; }
    for (uint32_t i = 0; i < prefab->nodes_count; ++i)
    {
        const sr_3d_node_t* node = &prefab->nodes[i];
        if ((node->flags & SR_3D_NODE_SKIN_POSED_BY_ANIMATION) != 0 && node->animation == index) { return prefab->meshes[node->object]->clips_count; }
    }
    return 0;
}

static bool sr_assets_load_prefab(const sr_assets_pack_t* pack, const sr_assets_t* assets, const sr_assets_file_prefab_t* record, sr_3d_prefab_t* prefab, sr_assets_arrays_t* arrays,
    sr_assets_error_t* error)
{
    const void* nodes;
    const void* meshes;
    const void* sprites;
    const void* cameras;
    const void* lights;
    const void* animation_records;
    const void* particle_records = NULL;
    const uint32_t particles_count = sr_assets_particles_count(&assets->sections[SR_ASSETS_TYPE_PREFAB], record);
    if (!sr_assets_array(pack, record->nodes_offset, record->nodes_count, sizeof(sr_3d_node_t), 4, false, &nodes, error, SR_ASSETS_OUTSIDE("nodes")) ||
        !sr_assets_array(pack, record->meshes_offset, record->meshes_count, sizeof(uint32_t), 4, false, &meshes, error, SR_ASSETS_OUTSIDE("meshes")) ||
        !sr_assets_array(pack, record->sprites_offset, record->sprites_count, sizeof(uint32_t), 4, false, &sprites, error, SR_ASSETS_OUTSIDE("sprites")) ||
        !sr_assets_array(pack, record->cameras_offset, record->cameras_count, sizeof(sr_3d_node_camera_t), 4, false, &cameras, error, SR_ASSETS_OUTSIDE("cameras")) ||
        !sr_assets_array(pack, record->lights_offset, record->lights_count, sizeof(sr_3d_node_light_t), 4, false, &lights, error, SR_ASSETS_OUTSIDE("lights")) ||
        !sr_assets_array(pack, record->animations_offset, record->animations_count, sizeof(sr_assets_file_animation_t), 4, false, &animation_records, error, SR_ASSETS_OUTSIDE("animations")) ||
        (particles_count != 0 && !sr_assets_array(pack, record->particles_offset, particles_count, sizeof(sr_assets_file_particles_t), 4, false, &particle_records, error, SR_ASSETS_OUTSIDE("particles"))))
    {
        return false;
    }
    sr_3d_prefab_animation_t* animations = arrays->animations;
    *prefab = (sr_3d_prefab_t){ .nodes = (const sr_3d_node_t*)nodes, .meshes = arrays->meshes, .sprites = arrays->sprites,
        .cameras = (const sr_3d_node_camera_t*)cameras, .lights = (const sr_3d_node_light_t*)lights, .animations = animations, .particles = arrays->particles,
        .nodes_count = record->nodes_count, .meshes_count = record->meshes_count, .sprites_count = record->sprites_count,
        .cameras_count = record->cameras_count, .lights_count = record->lights_count, .animations_count = record->animations_count,
        .particles_count = (uint16_t)particles_count };
    arrays->animations += record->animations_count;

    // The tables of what its nodes hold, then what is read in place.
    const sr_assets_section_t* all_meshes = &assets->sections[SR_ASSETS_TYPE_MESH];
    for (uint32_t i = 0; i < record->meshes_count; ++i)
    {
        const uint32_t mesh = ((const uint32_t*)meshes)[i];
        if (mesh >= all_meshes->count) { return sr_assets_refuse(error, "a mesh that isn't in the pack", (int32_t)mesh); }
        *arrays->meshes++ = (const sr_3d_mesh_t*)all_meshes->objects + mesh;
    }
    const sr_assets_section_t* all_sprites = &assets->sections[SR_ASSETS_TYPE_SPRITE];
    for (uint32_t i = 0; i < record->sprites_count; ++i)
    {
        const uint32_t sprite = ((const uint32_t*)sprites)[i];
        if (sprite >= all_sprites->count) { return sr_assets_refuse(error, "a sprite that isn't in the pack", (int32_t)sprite); }
        *arrays->sprites++ = (const sr_3d_sprite_t*)all_sprites->objects + sprite;
    }
    for (uint32_t i = 0; i < particles_count; ++i)
    {
        const sr_assets_file_particles_t* from = (const sr_assets_file_particles_t*)particle_records + i;
        if (from->sprite >= all_sprites->count) { sr_assets_refuse(error, "a sprite that isn't in the pack", (int32_t)from->sprite); return sr_assets_refuse_part(error, "particles", i); }
        if (!sr_assets_particles_fit(from, error)) { return sr_assets_refuse_part(error, "particles", i); }
        sr_3d_node_particles_t* particles = arrays->particles++;
        *particles = (sr_3d_node_particles_t){ .emitter = { .sprite = (const sr_3d_sprite_t*)all_sprites->objects + from->sprite, .rate = from->rate,
            .lifetime = from->lifetime, .lifetime_variation = from->lifetime_variation, .scale_birth = from->scale_birth, .scale_death = from->scale_death,
            .scale_variation = from->scale_variation, .fade_birth = from->fade_birth, .fade_death = from->fade_death, .flags = from->flags },
            .capacity = from->capacity, .burst = from->burst };
        for (uint32_t k = 0; k < 3; ++k)
        {
            particles->emitter.position_variation[k] = from->position_variation[k];
            particles->emitter.velocity[k] = from->velocity[k];
            particles->emitter.velocity_variation[k] = from->velocity_variation[k];
            particles->emitter.acceleration[k] = from->acceleration[k];
        }
    }
    for (uint32_t i = 0; i < prefab->cameras_count; ++i)
    {
        if (!sr_assets_camera_fits(&prefab->cameras[i], error)) { return sr_assets_refuse_part(error, "camera", i); }
    }
    for (uint32_t i = 0; i < prefab->lights_count; ++i)
    {
        if (prefab->lights[i].type > SR_3D_NODE_LIGHT_SPOT)
        {
            sr_assets_refuse(error, "an unknown type", prefab->lights[i].type);
            return sr_assets_refuse_part(error, "light", i);
        }
    }
    for (uint32_t i = 0; i < prefab->nodes_count; ++i)
    {
        if (!sr_assets_node_fits(prefab, i, error)) { return sr_assets_refuse_part(error, "node", i); }
    }

    for (uint32_t i = 0; i < prefab->animations_count; ++i)
    {
        if (!sr_assets_load_animation(pack, assets, (const sr_assets_file_animation_t*)animation_records + i, prefab, &animations[i], error)) { return sr_assets_refuse_part(error, "animation", i); }
    }
    // A skin that an animation poses plays its mesh's clip of the same index.
    for (uint32_t i = 0; i < prefab->nodes_count; ++i)
    {
        const sr_3d_node_t* node = &prefab->nodes[i];
        if ((node->flags & SR_3D_NODE_SKIN_POSED_BY_ANIMATION) == 0)
        {
            if (node->animation == 0) { continue; }
            sr_assets_refuse(error, "an animation without SR_3D_NODE_SKIN_POSED_BY_ANIMATION", node->animation);
            return sr_assets_refuse_part(error, "node", i);
        }
        if (node->animation >= prefab->animations_count || node->kind != SR_3D_NODE_KIND_MESH)
        {
            sr_assets_refuse(error, "a skin posed by an animation, without a mesh or that animation", node->animation);
            return sr_assets_refuse_part(error, "node", i);
        }
        const sr_3d_mesh_t* mesh = prefab->meshes[node->object];
        // The first that the animation poses is this node at the latest, and those before it are checked.
        if (mesh->skin == NULL || mesh->clips_count < sr_assets_animation_clips_count(prefab, node->animation))
        {
            sr_assets_refuse(error, "a mesh with no skin, or with fewer clips than the animation that poses it", node->animation);
            return sr_assets_refuse_part(error, "node", i);
        }
    }
    // Animations played on one node change clips together, so each has as many, but those that
    // have none to play.
    for (uint32_t i = 1; i < prefab->animations_count; ++i)
    {
        for (uint32_t j = i; j-- > 0;)
        {
            if (animations[j].node != animations[i].node) { continue; }
            const uint32_t clips_count = sr_assets_animation_clips_count(prefab, i);
            const uint32_t others_count = sr_assets_animation_clips_count(prefab, j);
            if (clips_count != 0 && others_count != 0 && clips_count != others_count)
            {
                sr_assets_refuse(error, "other than as many clips as another animation of its node", (int32_t)clips_count);
                return sr_assets_refuse_part(error, "animation", i);
            }
            if (others_count != 0) { break; } // Those before it are checked against it.
        }
    }
    return true;
}

static bool sr_assets_load_scene(const sr_assets_t* assets, const sr_assets_file_scene_t* record, sr_3d_scene_t* scene, sr_assets_error_t* error)
{
    const sr_assets_section_t* prefabs = &assets->sections[SR_ASSETS_TYPE_PREFAB];
    const sr_assets_section_t* textures = &assets->sections[SR_ASSETS_TYPE_TEXTURE];
    const sr_3d_prefab_t* environment = NULL;
    const sr_backbuffer_t* image = NULL;
    if (record->environment != SR_ASSETS_NONE)
    {
        if (record->environment >= prefabs->count) { return sr_assets_refuse(error, "an environment that isn't in the pack", (int32_t)record->environment); }
        environment = (const sr_3d_prefab_t*)prefabs->objects + record->environment;
    }
    if (record->background_texture != SR_ASSETS_NONE)
    {
        if (record->background_texture >= textures->count) { return sr_assets_refuse(error, "a background that isn't in the pack", (int32_t)record->background_texture); }
        image = (const sr_backbuffer_t*)textures->objects + record->background_texture;
        if ((image->type & sr_backbuffer_type_bitmap) != 0) { return sr_assets_refuse(error, "a bitmap for a background", (int32_t)record->background_texture); }
    }
    if (record->camera != 0 &&
        (environment == NULL || record->camera >= environment->nodes_count || environment->nodes[record->camera].kind != SR_3D_NODE_KIND_CAMERA))
    {
        return sr_assets_refuse(error, "a camera that isn't a camera node of its environment", record->camera);
    }
    if (record->clear > SR_3D_SCENE_CLEAR_COLOR) { return sr_assets_refuse(error, "an unknown clear", record->clear); }
    const sr_3d_fog_t* fog = record->fog.far_distance != 0 ? &record->fog : NULL;
    if (fog != NULL && (fog->near_distance < 0 || fog->far_distance <= fog->near_distance)) { return sr_assets_refuse(error, "a fog that starts behind the camera or past its end", fog->near_distance); }
    *scene = (sr_3d_scene_t){ .environment = environment, .background_image = image, .fog = fog, .camera = record->camera, .clear = record->clear,
        .background_color = { record->background_color[0], record->background_color[1], record->background_color[2] } };
    return true;
}

// Makes every section's structs in the block, in an order in which what they refer to is
// made first. The error's type and index are kept at the asset being made.
static bool sr_assets_make(const sr_assets_pack_t* pack, sr_assets_t* assets, sr_assets_arrays_t* arrays, sr_assets_error_t* error)
{
    sr_assets_section_t* sections = assets->sections;

    sr_assets_section_t* textures = &sections[SR_ASSETS_TYPE_TEXTURE];
    error->type = SR_ASSETS_TYPE_TEXTURE;
    for (uint32_t i = 0; i < textures->count; ++i)
    {
        error->index = (int32_t)i;
        if (!sr_assets_load_texture(pack, (const sr_assets_file_texture_t*)sr_assets_record(textures, i), (sr_backbuffer_t*)textures->objects + i, &arrays->converted, error)) { return false; }
    }

    sr_assets_section_t* sheets = &sections[SR_ASSETS_TYPE_SHEET];
    error->type = SR_ASSETS_TYPE_SHEET;
    for (uint32_t i = 0; i < sheets->count; ++i)
    {
        error->index = (int32_t)i;
        const sr_assets_file_sheet_t* record = (const sr_assets_file_sheet_t*)sr_assets_record(sheets, i);
        if (record->texture >= textures->count) { return sr_assets_refuse(error, "a texture that isn't in the pack", (int32_t)record->texture); }
        sr_sprite_sheet_t* sheet = (sr_sprite_sheet_t*)sheets->objects + i;
        *sheet = (sr_sprite_sheet_t){ .image = (const sr_backbuffer_t*)textures->objects + record->texture, .x = record->x, .y = record->y,
            .w = record->w, .h = record->h, .stride_x = record->stride_x, .stride_y = record->stride_y, .columns = record->columns, .count = record->count };
        if (sheets->record_size > SR_ASSETS_SHEET_SIZE_NO_FRAMES && record->frames_offset != 0)
        {
            if (!sr_assets_load_frames(pack, record->frames_offset, sheet, error)) { return false; }
        }
        else if (!sr_assets_sheet_fits(sheet)) { return sr_assets_refuse(error, "frames outside its texture", 0); }
    }

    sr_assets_section_t* sprites = &sections[SR_ASSETS_TYPE_SPRITE];
    error->type = SR_ASSETS_TYPE_SPRITE;
    for (uint32_t i = 0; i < sprites->count; ++i)
    {
        error->index = (int32_t)i;
        const sr_assets_file_sprite_t* record = (const sr_assets_file_sprite_t*)sr_assets_record(sprites, i);
        const int8_t layer = (int8_t)(sprites->record_size > SR_ASSETS_SPRITE_SIZE_NO_LAYER ? record->layer : 0);
        if (record->sheet >= sheets->count) { return sr_assets_refuse(error, "a sheet that isn't in the pack", (int32_t)record->sheet); }
        if (!sr_assets_layer_fits(layer)) { return sr_assets_refuse(error, "a layer that isn't from -63 to 63", layer); }
        *((sr_3d_sprite_t*)sprites->objects + i) = (sr_3d_sprite_t){ .sheet = (const sr_sprite_sheet_t*)sheets->objects + record->sheet,
            .size = { record->size[0], record->size[1] }, .anchor = record->anchor, .compositing = record->compositing, .color = sr_assets_pixel(record->color), .layer = layer };
    }

    sr_assets_section_t* materials = &sections[SR_ASSETS_TYPE_MATERIAL];
    error->type = SR_ASSETS_TYPE_MATERIAL;
    for (uint32_t i = 0; i < materials->count; ++i)
    {
        error->index = (int32_t)i;
        const sr_assets_file_material_t* record = (const sr_assets_file_material_t*)sr_assets_record(materials, i);
        if (record->texture != SR_ASSETS_NONE && record->texture >= textures->count) { return sr_assets_refuse(error, "a texture that isn't in the pack", (int32_t)record->texture); }
        if (!sr_assets_layer_fits(record->layer)) { return sr_assets_refuse(error, "a layer that isn't from -63 to 63", record->layer); }
        sr_3d_material_t* material = (sr_3d_material_t*)materials->objects + i;
        *material = (sr_3d_material_t){
            .emissive = { record->emissive[0], record->emissive[1], record->emissive[2] },
            .diffuse = { record->diffuse[0], record->diffuse[1], record->diffuse[2] },
            .specular = { record->specular[0], record->specular[1], record->specular[2] },
            .shininess = record->shininess, .transparency = record->transparency,
            .diffuse_map = record->texture == SR_ASSETS_NONE ? NULL : (const sr_backbuffer_t*)textures->objects + record->texture,
            .compositing = record->compositing, .texture_blend = record->texture_blend, .texture_wrap = record->texture_wrap,
            .shading = record->shading, .culling = record->culling, .perspective = record->perspective, .layer = record->layer,
            .depth_offset_factor = record->depth_offset_factor, .depth_offset_units = record->depth_offset_units };
        if (materials->record_size > SR_ASSETS_MATERIAL_SIZE_NO_TEXCOORDS)
        {
            for (uint32_t k = 0; k < 2; ++k)
            {
                material->texcoord_scale[k] = record->texcoord_scale[k];
                material->texcoord_offset[k] = record->texcoord_offset[k];
            }
        }
    }

    sr_assets_section_t* clips = &sections[SR_ASSETS_TYPE_CLIP];
    error->type = SR_ASSETS_TYPE_CLIP;
    for (uint32_t i = 0; i < clips->count; ++i)
    {
        error->index = (int32_t)i;
        const sr_assets_file_clip_t* record = (const sr_assets_file_clip_t*)sr_assets_record(clips, i);
        const void* times;
        if (record->frames_count == 0) { return sr_assets_refuse(error, "no key frames", 0); }
        if (record->loops > 1) { return sr_assets_refuse(error, "a loops that isn't 0 or 1", record->loops); }
        if (!sr_assets_array(pack, record->frame_times_offset, (uint32_t)record->frames_count + record->loops, 4, 4, true, &times, error, SR_ASSETS_OUTSIDE("key frames' times"))) { return false; }
        if (times == NULL && record->frames_per_second <= 0) { return sr_assets_refuse(error, "neither times nor a frame rate above 0", record->frames_per_second); }
        *((sr_3d_animation_clip_t*)clips->objects + i) = (sr_3d_animation_clip_t){ .frame_times = (const sr_fixed_t*)times,
            .frames_per_second = record->frames_per_second, .first_frame = record->first_frame, .frames_count = record->frames_count, .loops = record->loops != 0 };
    }

    sr_assets_section_t* meshes = &sections[SR_ASSETS_TYPE_MESH];
    error->type = SR_ASSETS_TYPE_MESH;
    for (uint32_t i = 0; i < meshes->count; ++i)
    {
        error->index = (int32_t)i;
        if (!sr_assets_load_mesh(pack, assets, (const sr_assets_file_mesh_t*)sr_assets_record(meshes, i), (sr_3d_mesh_t*)meshes->objects + i, &arrays->submeshes, &arrays->skins, error)) { return false; }
    }

    sr_assets_section_t* fonts = &sections[SR_ASSETS_TYPE_FONT];
    error->type = SR_ASSETS_TYPE_FONT;
    for (uint32_t i = 0; i < fonts->count; ++i)
    {
        error->index = (int32_t)i;
        if (!sr_assets_load_font(pack, assets, (const sr_assets_file_font_t*)sr_assets_record(fonts, i), (sr_font_t*)fonts->objects + i, error)) { return false; }
    }

    sr_assets_section_t* prefabs = &sections[SR_ASSETS_TYPE_PREFAB];
    error->type = SR_ASSETS_TYPE_PREFAB;
    for (uint32_t i = 0; i < prefabs->count; ++i)
    {
        error->index = (int32_t)i;
        if (!sr_assets_load_prefab(pack, assets, (const sr_assets_file_prefab_t*)sr_assets_record(prefabs, i), (sr_3d_prefab_t*)prefabs->objects + i, arrays, error)) { return false; }
    }

    sr_assets_section_t* scenes = &sections[SR_ASSETS_TYPE_SCENE];
    error->type = SR_ASSETS_TYPE_SCENE;
    for (uint32_t i = 0; i < scenes->count; ++i)
    {
        error->index = (int32_t)i;
        if (!sr_assets_load_scene(assets, (const sr_assets_file_scene_t*)sr_assets_record(scenes, i), (sr_3d_scene_t*)scenes->objects + i, error)) { return false; }
    }
    return true;
}

// Checks the names section and keeps its records. Each name's bytes and its 0 must be in the pack,
// which a constant-time check per name says; a name that doesn't hash to its id is only wrong, not
// unsafe, so it isn't hashed.
static bool sr_assets_load_names(const sr_assets_pack_t* pack, const sr_assets_file_section_t* entry, sr_assets_t* assets, sr_assets_error_t* error)
{
    const void* records;
    if (entry->record_size < sizeof(sr_assets_file_name_t) || (entry->record_size & 3u) != 0 || entry->ids_count != 0 || entry->ids_offset != 0 || entry->count == 0)
    {
        return sr_assets_refuse(error, "a record size or counts that it can't have", entry->record_size);
    }
    if (!sr_assets_array(pack, entry->records_offset, entry->count, entry->record_size, 4, false, &records, error, SR_ASSETS_OUTSIDE("records"))) { return false; }
    for (uint32_t i = 0; i < entry->count; ++i)
    {
        const sr_assets_file_name_t* name = (const sr_assets_file_name_t*)(const void*)((const uint8_t*)records + (size_t)i * entry->record_size);
        const uint64_t end = (uint64_t)name->offset + name->length;
        error->index = (int32_t)i;
        if (name->offset == 0 || end >= pack->size || pack->data[end] != 0) { return sr_assets_refuse(error, "text outside the pack, or with no 0 at its end", (int32_t)name->offset); }
        if (i > 0 && name->hash <= ((const sr_assets_file_name_t*)(const void*)((const uint8_t*)records + (size_t)(i - 1u) * entry->record_size))->hash)
        {
            return sr_assets_refuse(error, "a hash that isn't above the last one's", 0);
        }
    }
    assets->pack = pack->data;
    assets->names = (const uint8_t*)records;
    assets->name_record_size = entry->record_size;
    assets->names_count = entry->count;
    return true;
}

// Rounds a size up to the block's alignment, which every struct in it is aligned to.
#define SR_ASSETS_ALIGN(n) (((uint64_t)(n) + 15u) & ~(uint64_t)15u)

// Notes a failure that no section is to blame for, for sr_assets_load_with_args() to return.
static sr_assets_t* sr_assets_fail(sr_assets_error_t* error, sr_assets_error_kind_t kind, const char* reason, uint32_t value)
{
    *error = (sr_assets_error_t){ .kind = kind, .reason = reason, .value = (int32_t)value, .index = -1 };
    return NULL;
}

sr_assets_t* sr_assets_load_with_args(const void* data, uint32_t size, sr_assets_load_args_t args)
{
    assert(data != NULL);
    const sr_allocator_t allocator = args.allocator;
    sr_assets_error_t unread;
    sr_assets_error_t* error = args.error != NULL ? args.error : &unread;
    *error = (sr_assets_error_t){ .kind = SR_ASSETS_ERROR_NONE, .index = -1 };

    const sr_assets_file_header_t* header = (const sr_assets_file_header_t*)data;
    if (((uintptr_t)data & 3u) != 0) { return sr_assets_fail(error, SR_ASSETS_ERROR_NOT_A_PACK, "bytes that aren't 4-byte aligned", 0); }
    if (size < sizeof(*header) || memcmp(header->magic, SR_ASSETS_MAGIC, 4) != 0) { return sr_assets_fail(error, SR_ASSETS_ERROR_NOT_A_PACK, "not an asset pack", 0); }
    if (header->version != SR_ASSETS_FORMAT_VERSION) { return sr_assets_fail(error, SR_ASSETS_ERROR_VERSION, "a format version that this build can't read", header->version); }
    if (header->fixed_shift != SR_FIXED_SHIFT) { return sr_assets_fail(error, SR_ASSETS_ERROR_FIXED_SHIFT, "an SR_FIXED_SHIFT that isn't this build's", header->fixed_shift); }
    if (header->size > size) { return sr_assets_fail(error, SR_ASSETS_ERROR_TRUNCATED, "a size larger than the bytes given", header->size); }
    if (header->size < sizeof(*header)) { return sr_assets_fail(error, SR_ASSETS_ERROR_NOT_A_PACK, "a size smaller than its header", header->size); }
    const sr_assets_pack_t pack = { (const uint8_t*)data, header->size };
    const void* directory;
    if (!sr_assets_array(&pack, header->sections_offset, header->sections_count, sizeof(sr_assets_file_section_t), 4, false, &directory, error, SR_ASSETS_OUTSIDE("sections")))
    {
        error->kind = SR_ASSETS_ERROR_NOT_A_PACK;
        return NULL;
    }

    // The sections of the types this build knows, checked; the others skipped.
    sr_assets_t found;
    memset(&found, 0, sizeof(found));
    bool seen[SR_ASSETS_TYPES] = { false };
    for (uint32_t i = 0; i < header->sections_count; ++i)
    {
        const sr_assets_file_section_t* entry = (const sr_assets_file_section_t*)directory + i;
        if (entry->type > SR_ASSETS_TYPE_NAMES) { continue; }
        error->type = (sr_assets_type_t)entry->type;
        error->index = -1;
        if (entry->type == SR_ASSETS_TYPE_NAMES)
        {
            if (found.names != NULL)
            {
                sr_assets_refuse(error, "a second section of its type", 0);
                return NULL;
            }
            if (!sr_assets_load_names(&pack, entry, &found, error)) { return NULL; }
            continue;
        }
        const uint32_t type = entry->type;
        const void* records;
        const void* ids;
        if (seen[type])
        {
            sr_assets_refuse(error, "a second section of its type", 0);
            return NULL;
        }
        if (entry->record_size < sr_assets_smallest_record_sizes[type] || (entry->record_size & 3u) != 0)
        {
            sr_assets_refuse(error, "a record size that it can't have", entry->record_size);
            return NULL;
        }
        if (entry->ids_count > entry->count)
        {
            sr_assets_refuse(error, "more ids than assets", (int32_t)entry->ids_count);
            return NULL;
        }
        if (!sr_assets_array(&pack, entry->records_offset, entry->count, entry->record_size, 4, false, &records, error, SR_ASSETS_OUTSIDE("records")) ||
            !sr_assets_array(&pack, entry->ids_offset, entry->ids_count, sizeof(sr_assets_file_id_t), 4, false, &ids, error, SR_ASSETS_OUTSIDE("ids")))
        {
            return NULL;
        }
        const sr_assets_file_id_t* id = (const sr_assets_file_id_t*)ids;
        for (uint32_t j = 0; j < entry->ids_count; ++j)
        {
            if (id[j].index >= entry->count || (j > 0 && id[j].hash <= id[j - 1].hash))
            {
                sr_assets_refuse(error, "an id of no asset, or that isn't above the last one", (int32_t)j);
                return NULL;
            }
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

    // The block: the pack's own struct, then each type's structs, then the arrays
    // that the meshes and prefabs point to, then any converted pixels. The counts aren't checked yet, so their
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
    uint64_t prefab_meshes_count = 0;
    uint64_t prefab_sprites_count = 0;
    uint64_t animations_count = 0;
    uint64_t particles_count = 0;
    const sr_assets_section_t* prefabs = &found.sections[SR_ASSETS_TYPE_PREFAB];
    for (uint32_t i = 0; i < prefabs->count; ++i)
    {
        const sr_assets_file_prefab_t* record = (const sr_assets_file_prefab_t*)sr_assets_record(prefabs, i);
        prefab_meshes_count += record->meshes_count;
        prefab_sprites_count += record->sprites_count;
        animations_count += record->animations_count;
        particles_count += sr_assets_particles_count(prefabs, record);
    }
    const uint64_t prefab_meshes_offset = bytes;
    bytes += SR_ASSETS_ALIGN(prefab_meshes_count * sizeof(const sr_3d_mesh_t*));
    const uint64_t prefab_sprites_offset = bytes;
    bytes += SR_ASSETS_ALIGN(prefab_sprites_count * sizeof(const sr_3d_sprite_t*));
    const uint64_t animations_offset = bytes;
    bytes += SR_ASSETS_ALIGN(animations_count * sizeof(sr_3d_prefab_animation_t));
    const uint64_t particles_offset = bytes;
    bytes += SR_ASSETS_ALIGN(particles_count * sizeof(sr_3d_node_particles_t));
    const uint64_t pixels_offset = bytes;
#if !defined(SR_PIXEL_RGB565_SWAPPED)
    const sr_assets_section_t* textures = &found.sections[SR_ASSETS_TYPE_TEXTURE];
    for (uint32_t i = 0; i < textures->count; ++i)
    {
        const sr_assets_file_texture_t* record = (const sr_assets_file_texture_t*)sr_assets_record(textures, i);
        bytes += sr_assets_converted_size(record);
    }
#endif

    uint8_t* block = bytes == (size_t)bytes ? (uint8_t*)allocator.allocate(allocator.data, (size_t)bytes) : NULL;
    if (block == NULL) { return sr_assets_fail(error, SR_ASSETS_ERROR_MEMORY, "not enough memory", 0); }
    memset(block, 0, (size_t)bytes);
    sr_assets_t* assets = (sr_assets_t*)block;
    *assets = found;
    assets->allocator = allocator;
    for (uint32_t type = 0; type < SR_ASSETS_TYPES; ++type) { assets->sections[type].objects = block + offsets[type]; }
    sr_assets_arrays_t arrays = { .converted = block + pixels_offset, .submeshes = (sr_3d_submesh_t*)(block + submeshes_offset), .skins = (sr_3d_skin_t*)(block + skins_offset),
        .meshes = (const sr_3d_mesh_t**)(block + prefab_meshes_offset), .sprites = (const sr_3d_sprite_t**)(block + prefab_sprites_offset),
        .animations = (sr_3d_prefab_animation_t*)(block + animations_offset), .particles = (sr_3d_node_particles_t*)(block + particles_offset) };
    if (!sr_assets_make(&pack, assets, &arrays, error))
    {
        allocator.free(allocator.data, block);
        // Its id, if it has one, and its name, which is in the pack's bytes.
        const sr_assets_section_t* section = &found.sections[error->type];
        for (uint32_t i = 0; i < section->ids_count; ++i)
        {
            if (section->ids[i].index != (uint32_t)error->index) { continue; }
            error->id = section->ids[i].hash;
            error->name = sr_assets_name(&found, error->id);
            break;
        }
        return NULL;
    }
    *error = (sr_assets_error_t){ .kind = SR_ASSETS_ERROR_NONE, .index = -1 };
    return assets;
}

void sr_assets_error_text(const sr_assets_error_t* error, char* text, size_t size)
{
    assert(error != NULL && text != NULL && size > 0);
    static const char* const types[SR_ASSETS_TYPES + 1] = { "texture", "sheet", "sprite", "material", "mesh", "clip", "font", "prefab", "scene", "name" };
    char asset[24] = "";
    char id[16] = "";
    char part[32] = "";
    char value[16] = "";
    if (error->kind == SR_ASSETS_ERROR_INVALID)
    {
        if (error->index < 0) { snprintf(asset, sizeof(asset), "%s section", types[error->type]); }
        else { snprintf(asset, sizeof(asset), "%s %d", types[error->type], (int)error->index); }
        if (error->name == NULL && error->id != 0) { snprintf(id, sizeof(id), " (0x%08x)", (unsigned)error->id); }
        if (error->part != NULL) { snprintf(part, sizeof(part), ", %s %u", error->part, (unsigned)error->part_index); }
    }
    if (error->value != 0) { snprintf(value, sizeof(value), " (%d)", (int)error->value); }
    const bool named = error->name != NULL;
    snprintf(text, size, "%s%s%s%s%s%s%s%s%s", asset, id, named ? " \"" : "", named ? error->name : "", named ? "\"" : "", part,
        asset[0] != 0 ? ": " : "", error->reason != NULL ? error->reason : "no error", value);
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

const char* sr_assets_name(const sr_assets_t* assets, uint32_t id)
{
    assert(assets != NULL);
    uint32_t first = 0;
    uint32_t end = assets->names_count;
    while (first < end)
    {
        const uint32_t middle = first + (end - first) / 2u;
        const sr_assets_file_name_t* name = (const sr_assets_file_name_t*)(const void*)(assets->names + (size_t)middle * assets->name_record_size);
        if (name->hash == id) { return (const char*)assets->pack + name->offset; }
        if (name->hash < id) { first = middle + 1u; } else { end = middle; }
    }
    return NULL;
}

uint32_t sr_assets_count(const sr_assets_t* assets, sr_assets_type_t type)
{
    assert(assets != NULL);
    return (uint32_t)type < SR_ASSETS_TYPES ? assets->sections[type].ids_count : 0;
}

const void* sr_assets_at(const sr_assets_t* assets, sr_assets_type_t type, uint32_t index, uint32_t* id)
{
    assert(assets != NULL);
    if ((uint32_t)type >= SR_ASSETS_TYPES) { return NULL; }
    const sr_assets_section_t* section = &assets->sections[type];
    if (index >= section->ids_count) { return NULL; }
    if (id != NULL) { *id = section->ids[index].hash; }
    return section->objects + (size_t)section->ids[index].index * section->object_size;
}

#if SR_ASSETS_WRITER

#include <stdlib.h>

// The size of each type's records as written.
static const uint32_t sr_assets_record_sizes[SR_ASSETS_TYPES] =
{
    sizeof(sr_assets_file_texture_t), sizeof(sr_assets_file_sheet_t), sizeof(sr_assets_file_sprite_t),
    sizeof(sr_assets_file_material_t), sizeof(sr_assets_file_mesh_t), sizeof(sr_assets_file_clip_t), sizeof(sr_assets_file_font_t),
    sizeof(sr_assets_file_prefab_t), sizeof(sr_assets_file_scene_t)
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
    sr_assets_writer_list_t names;                              // sr_assets_writer_name_t: what the names section holds, if it is written.
    uint32_t* first_clips;                                      // Each mesh's first clip, then each prefab's.
    uint8_t* data;                                              // The pack as it is written.
    uint32_t size;
    uint32_t capacity;
} sr_assets_writer_t;

// A name to write, and its hash.
typedef struct
{
    uint32_t hash;
    const char* text;
} sr_assets_writer_name_t;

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

// Adds clips as they are, even those that are there already, so that they follow one another.
static void sr_assets_writer_add_clips(sr_assets_writer_t* writer, const sr_3d_animation_clip_t* clips, uint32_t count)
{
    for (uint32_t i = 0; clips != NULL && i < count; ++i)
    {
        const void** room = (const void**)sr_assets_writer_grow(writer, &writer->objects[SR_ASSETS_TYPE_CLIP], sizeof(const void*));
        if (room != NULL) { *room = &clips[i]; }
    }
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
    // Its mipmaps' texels are written together after its rows, as if they were a last row.
    const uint32_t mipmaps_texels = sr_assets_mipmaps_texels(width, height, image->mipmaps_count);
    record->mipmaps_count = image->mipmaps_count;
    if ((image->type & sr_backbuffer_type_alpha) != 0)
    {
        record->kind = SR_ASSETS_TEXTURE_ALPHA;
        record->pitch = (uint16_t)(width * 4u);
        const uint32_t offset = sr_assets_writer_reserve(writer, ((size_t)width * height + mipmaps_texels) * 4u);
        if (offset == 0) { return; }
        for (uint32_t y = 0; y <= height; ++y)
        {
            const sr_alpha_texel_t* row = (const sr_alpha_texel_t*)(const void*)(image->buffer + (size_t)y * image->pitch);
            uint8_t* out = writer->data + offset + (size_t)y * width * 4u;
            const uint32_t texels = y < height ? width : mipmaps_texels;
            for (uint32_t x = 0; x < texels; ++x)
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
    const uint32_t offset = sr_assets_writer_reserve(writer, ((size_t)width * height + mipmaps_texels) * 2u);
    if (offset == 0) { return; }
    for (uint32_t y = 0; y <= height; ++y)
    {
        const sr_pixel_t* row = (const sr_pixel_t*)(image->buffer + (size_t)y * image->pitch);
        uint8_t* out = writer->data + offset + (size_t)y * width * 2u;
        const uint32_t texels = y < height ? width : mipmaps_texels;
        for (uint32_t x = 0; x < texels; ++x)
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

// Writes a prefab and its animations, whose clips follow one another from first_clip.
static void sr_assets_writer_prefab(sr_assets_writer_t* writer, const sr_3d_prefab_t* prefab, uint32_t first_clip, sr_assets_file_prefab_t* record)
{
    memset(record, 0, sizeof(*record));
    record->nodes_count = prefab->nodes_count;
    record->nodes_offset = sr_assets_writer_array(writer, prefab->nodes, (size_t)prefab->nodes_count * sizeof(sr_3d_node_t));
    record->cameras_count = prefab->cameras_count;
    record->cameras_offset = sr_assets_writer_array(writer, prefab->cameras, (size_t)prefab->cameras_count * sizeof(sr_3d_node_camera_t));
    record->lights_count = prefab->lights_count;
    record->lights_offset = sr_assets_writer_array(writer, prefab->lights, (size_t)prefab->lights_count * sizeof(sr_3d_node_light_t));
    record->meshes_count = prefab->meshes_count;
    record->meshes_offset = prefab->meshes_count == 0 ? 0 : sr_assets_writer_reserve(writer, (size_t)prefab->meshes_count * sizeof(uint32_t));
    record->sprites_count = prefab->sprites_count;
    record->sprites_offset = prefab->sprites_count == 0 ? 0 : sr_assets_writer_reserve(writer, (size_t)prefab->sprites_count * sizeof(uint32_t));
    for (uint32_t i = 0; i < prefab->meshes_count && !writer->failed; ++i)
    {
        ((uint32_t*)(void*)(writer->data + record->meshes_offset))[i] = sr_assets_writer_find(writer, SR_ASSETS_TYPE_MESH, prefab->meshes[i]);
    }
    for (uint32_t i = 0; i < prefab->sprites_count && !writer->failed; ++i)
    {
        ((uint32_t*)(void*)(writer->data + record->sprites_offset))[i] = sr_assets_writer_find(writer, SR_ASSETS_TYPE_SPRITE, prefab->sprites[i]);
    }

    record->particles_count = prefab->particles_count;
    record->particles_offset = prefab->particles_count == 0 ? 0 : sr_assets_writer_reserve(writer, (size_t)prefab->particles_count * sizeof(sr_assets_file_particles_t));
    for (uint32_t i = 0; i < prefab->particles_count && !writer->failed; ++i)
    {
        const sr_3d_particles_emitter_t* emitter = &prefab->particles[i].emitter;
        sr_assets_file_particles_t particles = { .sprite = sr_assets_writer_find(writer, SR_ASSETS_TYPE_SPRITE, emitter->sprite), .rate = emitter->rate,
            .lifetime = emitter->lifetime, .lifetime_variation = emitter->lifetime_variation, .scale_birth = emitter->scale_birth, .scale_death = emitter->scale_death,
            .scale_variation = emitter->scale_variation, .capacity = prefab->particles[i].capacity, .burst = prefab->particles[i].burst,
            .fade_birth = emitter->fade_birth, .fade_death = emitter->fade_death, .flags = emitter->flags };
        for (uint32_t k = 0; k < 3; ++k)
        {
            particles.position_variation[k] = emitter->position_variation[k];
            particles.velocity[k] = emitter->velocity[k];
            particles.velocity_variation[k] = emitter->velocity_variation[k];
            particles.acceleration[k] = emitter->acceleration[k];
        }
        memcpy(writer->data + record->particles_offset + i * sizeof(particles), &particles, sizeof(particles));
    }

    record->animations_count = prefab->animations_count;
    record->animations_offset = prefab->animations_count == 0 ? 0 : sr_assets_writer_reserve(writer, (size_t)prefab->animations_count * sizeof(sr_assets_file_animation_t));
    for (uint32_t i = 0; i < prefab->animations_count && !writer->failed; ++i)
    {
        const sr_3d_prefab_animation_t* animation = &prefab->animations[i];
        const uint16_t clips_count = animation->clips != NULL ? animation->clips_count : 0;
        const uint32_t channels = sr_assets_writer_array(writer, animation->channels, (size_t)animation->channels_count * sizeof(sr_3d_node_channel_t));
        const uint32_t frames = sr_assets_writer_array(writer, animation->frames, (size_t)animation->frames_count * animation->values_count * sizeof(int32_t));
        const sr_assets_file_animation_t animation_record = { channels, frames, first_clip,
            animation->channels_count, animation->values_count, animation->frames_count, clips_count, animation->node, 0 };
        first_clip += clips_count;
        if (!writer->failed) { memcpy(writer->data + record->animations_offset + i * sizeof(animation_record), &animation_record, sizeof(animation_record)); }
    }
}

static int sr_assets_writer_compare(const void* a, const void* b)
{
    const uint32_t x = ((const sr_assets_file_id_t*)a)->hash;
    const uint32_t y = ((const sr_assets_file_id_t*)b)->hash;
    return x < y ? -1 : x > y ? 1 : 0;
}

static int sr_assets_writer_compare_names(const void* a, const void* b)
{
    const uint32_t x = ((const sr_assets_writer_name_t*)a)->hash;
    const uint32_t y = ((const sr_assets_writer_name_t*)b)->hash;
    return x < y ? -1 : x > y ? 1 : 0;
}

// Adds a name to write. Its hash is worked out as the pack is written.
static void sr_assets_writer_add_name(sr_assets_writer_t* writer, const char* text)
{
    sr_assets_writer_name_t* name = (sr_assets_writer_name_t*)sr_assets_writer_grow(writer, &writer->names, sizeof(sr_assets_writer_name_t));
    if (name != NULL) { *name = (sr_assets_writer_name_t){ sr_assets_hash(text), text }; }
}

// Sorts the names by hash and keeps each once: false if two different names have the same hash.
static bool sr_assets_writer_sort_names(sr_assets_writer_t* writer)
{
    sr_assets_writer_name_t* names = (sr_assets_writer_name_t*)writer->names.items;
    if (names == NULL) { return true; }
    qsort(names, writer->names.count, sizeof(*names), sr_assets_writer_compare_names);
    uint32_t kept = 1;
    for (uint32_t i = 1; i < writer->names.count; ++i)
    {
        if (names[i].hash != names[kept - 1u].hash) { names[kept++] = names[i]; }
        else if (strcmp(names[i].text, names[kept - 1u].text) != 0) { return false; }
    }
    writer->names.count = kept;
    return true;
}

// Writes the names section's records and their bytes, after everything else.
static void sr_assets_writer_names(sr_assets_writer_t* writer, uint32_t section_offset)
{
    const uint32_t count = writer->names.count;
    const sr_assets_writer_name_t* names = (const sr_assets_writer_name_t*)writer->names.items;
    const uint32_t records = sr_assets_writer_reserve(writer, (size_t)count * sizeof(sr_assets_file_name_t));
    size_t bytes = 0;
    for (uint32_t i = 0; i < count; ++i) { bytes += strlen(names[i].text) + 1u; }
    uint32_t text = sr_assets_writer_reserve(writer, bytes);
    if (writer->failed) { return; }
    const sr_assets_file_section_t section = { SR_ASSETS_TYPE_NAMES, (uint16_t)sizeof(sr_assets_file_name_t), count, records, 0, 0 };
    memcpy(writer->data + section_offset, &section, sizeof(section));
    for (uint32_t i = 0; i < count; ++i)
    {
        const uint32_t length = (uint32_t)strlen(names[i].text);
        const sr_assets_file_name_t record = { names[i].hash, text, length };
        memcpy(writer->data + records + (size_t)i * sizeof(record), &record, sizeof(record));
        memcpy(writer->data + text, names[i].text, (size_t)length + 1u);
        text += length + 1u;
    }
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
                sr_assets_file_prefab_t prefab;
                sr_assets_file_scene_t scene;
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
                    (int16_t)(sheet->frames != NULL ? SR_ASSETS_SHEET_X_TABLE : sheet->x), sheet->y, sheet->w, sheet->h, sheet->stride_x, sheet->stride_y, sheet->columns, sheet->count,
                    sr_assets_writer_array(writer, sheet->frames, (sheet->count == 0 ? 1u : sheet->count) * sizeof(sr_sprite_frame_t)) };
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
                    { m->emissive.r, m->emissive.g, m->emissive.b }, { m->diffuse.r, m->diffuse.g, m->diffuse.b },
                    { m->specular.r, m->specular.g, m->specular.b }, m->shininess, m->transparency, m->depth_offset_factor, m->depth_offset_units,
                    sr_assets_writer_find(writer, SR_ASSETS_TYPE_TEXTURE, m->diffuse_map),
                    m->compositing, m->texture_blend, m->texture_wrap, m->shading, m->culling, m->perspective, m->layer, 0,
                    { m->texcoord_scale[0], m->texcoord_scale[1] }, { m->texcoord_offset[0], m->texcoord_offset[1] } };
                break;
            }
            case SR_ASSETS_TYPE_MESH:
                sr_assets_writer_mesh(writer, (const sr_3d_mesh_t*)object, writer->first_clips[i], &record.mesh);
                break;
            case SR_ASSETS_TYPE_FONT:
                sr_assets_writer_font(writer, (const sr_font_t*)object, &record.font);
                break;
            case SR_ASSETS_TYPE_PREFAB:
                sr_assets_writer_prefab(writer, (const sr_3d_prefab_t*)object, writer->first_clips[writer->objects[SR_ASSETS_TYPE_MESH].count + i], &record.prefab);
                break;
            case SR_ASSETS_TYPE_SCENE:
            {
                const sr_3d_scene_t* scene = (const sr_3d_scene_t*)object;
                static const sr_3d_fog_t no_fog = { { 0, 0, 0 }, 0, 0 };
                record.scene = (sr_assets_file_scene_t){ sr_assets_writer_find(writer, SR_ASSETS_TYPE_PREFAB, scene->environment),
                    sr_assets_writer_find(writer, SR_ASSETS_TYPE_TEXTURE, scene->background_image), scene->fog != NULL ? *scene->fog : no_fog, scene->camera, scene->clear,
                    { scene->background_color[0], scene->background_color[1], scene->background_color[2] }, { 0, 0 } };
                break;
            }
            default:
            {
                const sr_3d_animation_clip_t* clip = (const sr_3d_animation_clip_t*)object;
                const size_t times = (size_t)clip->frames_count + (clip->loops ? 1u : 0u);
                record.clip = (sr_assets_file_clip_t){ sr_assets_writer_array(writer, clip->frame_times, times * sizeof(sr_fixed_t)),
                    clip->frames_per_second, clip->first_frame, clip->frames_count, (uint8_t)(clip->loops ? 1u : 0u), { 0, 0, 0 } };
                break;
            }
            }
            if (!writer->failed) { memcpy(writer->data + records_offsets[type] + (size_t)i * sr_assets_record_sizes[type], &record, sr_assets_record_sizes[type]); }
        }
    }
}

// Lays the pack out: the header, the sections, their records and ids, then the arrays.
static void sr_assets_writer_layout(sr_assets_writer_t* writer, bool names)
{
    const uint32_t header = sr_assets_writer_reserve(writer, sizeof(sr_assets_file_header_t));
    SR_UNUSED(header);
    const uint32_t sections_count = SR_ASSETS_TYPES + (names ? 1u : 0u);
    const uint32_t sections = sr_assets_writer_reserve(writer, sections_count * sizeof(sr_assets_file_section_t));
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
    if (names) { sr_assets_writer_names(writer, sections + SR_ASSETS_TYPES * (uint32_t)sizeof(sr_assets_file_section_t)); }
    if (writer->failed) { return; }
    // The pack's end is 16-byte aligned, so that packs can be joined.
    sr_assets_writer_reserve(writer, 0);
    sr_assets_file_header_t file_header;
    memset(&file_header, 0, sizeof(file_header));
    memcpy(file_header.magic, SR_ASSETS_MAGIC, 4);
    file_header.version = SR_ASSETS_FORMAT_VERSION;
    file_header.fixed_shift = SR_FIXED_SHIFT;
    file_header.size = writer->size;
    file_header.sections_count = sections_count;
    file_header.sections_offset = sections;
    memcpy(writer->data, &file_header, sizeof(file_header));
}

bool sr_assets_write(const sr_assets_entry_t* entries, uint32_t count, sr_allocator_t allocator, void** pack, uint32_t* size)
{
    return sr_assets_write_with_args(entries, count, allocator, pack, size, (sr_assets_write_args_t){ .names = false });
}

bool sr_assets_write_with_args(const sr_assets_entry_t* entries, uint32_t count, sr_allocator_t allocator, void** pack, uint32_t* size,
    sr_assets_write_args_t args)
{
    assert(entries != NULL || count == 0);
    assert(args.extra_names != NULL || args.extra_names_count == 0);
    assert(pack != NULL && size != NULL);
    *pack = NULL;
    *size = 0;
    sr_assets_writer_t writer;
    memset(&writer, 0, sizeof(writer));
    writer.allocator = allocator;

    // The meshes, the prefabs and the scenes' environments, then the prefabs' meshes and sprites.
    for (uint32_t i = 0; i < count; ++i)
    {
        const sr_assets_entry_t* entry = &entries[i];
        if (entry->type == SR_ASSETS_TYPE_MESH || entry->type == SR_ASSETS_TYPE_PREFAB) { sr_assets_writer_add(&writer, (uint32_t)entry->type, entry->asset); }
        else if (entry->type == SR_ASSETS_TYPE_SCENE) { sr_assets_writer_add(&writer, SR_ASSETS_TYPE_PREFAB, ((const sr_3d_scene_t*)entry->asset)->environment); }
    }
    const uint32_t prefabs = writer.objects[SR_ASSETS_TYPE_PREFAB].count;
    for (uint32_t i = 0; i < prefabs; ++i)
    {
        const sr_3d_prefab_t* prefab = (const sr_3d_prefab_t*)sr_assets_writer_object(&writer, SR_ASSETS_TYPE_PREFAB, i);
        for (uint32_t j = 0; j < prefab->meshes_count; ++j) { sr_assets_writer_add(&writer, SR_ASSETS_TYPE_MESH, prefab->meshes[j]); }
        for (uint32_t j = 0; j < prefab->sprites_count; ++j) { sr_assets_writer_add(&writer, SR_ASSETS_TYPE_SPRITE, prefab->sprites[j]); }
        for (uint32_t j = 0; j < prefab->particles_count; ++j) { sr_assets_writer_add(&writer, SR_ASSETS_TYPE_SPRITE, prefab->particles[j].emitter.sprite); }
    }
    // Their clips in order, so that each mesh's and each animation's are a range.
    const uint32_t meshes = writer.objects[SR_ASSETS_TYPE_MESH].count;
    writer.first_clips = meshes + prefabs == 0 ? NULL : (uint32_t*)allocator.allocate(allocator.data, (size_t)(meshes + prefabs) * sizeof(uint32_t));
    if (meshes + prefabs != 0 && writer.first_clips == NULL) { writer.failed = true; }
    for (uint32_t i = 0; i < meshes && !writer.failed; ++i)
    {
        const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)sr_assets_writer_object(&writer, SR_ASSETS_TYPE_MESH, i);
        writer.first_clips[i] = writer.objects[SR_ASSETS_TYPE_CLIP].count;
        sr_assets_writer_add_clips(&writer, mesh->clips, mesh->clips_count);
    }
    for (uint32_t i = 0; i < prefabs && !writer.failed; ++i)
    {
        const sr_3d_prefab_t* prefab = (const sr_3d_prefab_t*)sr_assets_writer_object(&writer, SR_ASSETS_TYPE_PREFAB, i);
        writer.first_clips[meshes + i] = writer.objects[SR_ASSETS_TYPE_CLIP].count;
        for (uint32_t j = 0; j < prefab->animations_count; ++j) { sr_assets_writer_add_clips(&writer, prefab->animations[j].clips, prefab->animations[j].clips_count); }
    }
    // The other entries, then what they point to: a sprite's sheet before the sheets' images,
    // the meshes' materials before the materials' textures, and the fonts' and scenes' images.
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
    for (uint32_t i = 0; i < writer.objects[SR_ASSETS_TYPE_SCENE].count; ++i)
    {
        sr_assets_writer_add(&writer, SR_ASSETS_TYPE_TEXTURE, ((const sr_3d_scene_t*)sr_assets_writer_object(&writer, SR_ASSETS_TYPE_SCENE, i))->background_image);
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
    if (args.names)
    {
        for (uint32_t i = 0; i < count; ++i) { sr_assets_writer_add_name(&writer, entries[i].name); }
        for (uint32_t i = 0; i < args.extra_names_count; ++i)
        {
            assert(args.extra_names[i] != NULL);
            sr_assets_writer_add_name(&writer, args.extra_names[i]);
        }
        written = written && !writer.failed && sr_assets_writer_sort_names(&writer);
    }

    if (written) { sr_assets_writer_layout(&writer, args.names && writer.names.count != 0); }
    written = written && !writer.failed;
    for (uint32_t type = 0; type < SR_ASSETS_TYPES; ++type)
    {
        if (writer.objects[type].items != NULL) { allocator.free(allocator.data, writer.objects[type].items); }
        if (writer.ids[type].items != NULL) { allocator.free(allocator.data, writer.ids[type].items); }
    }
    if (writer.names.items != NULL) { allocator.free(allocator.data, writer.names.items); }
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
