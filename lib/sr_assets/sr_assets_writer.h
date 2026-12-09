// SPDX-License-Identifier: Zlib
// Copyright (c) 2026 Michael Steliaros. The licence is at the end of this file.

#ifndef SR_ASSETS_WRITER_H_
#define SR_ASSETS_WRITER_H_

#include "sr_assets.h"

#ifdef  __cplusplus
extern "C" {
#endif

/**
 *  @file sr_assets_writer.h
 *  Writes an asset pack (sr_assets.h) from the library's structs in memory, in a single header:
 *  for tools that turn generated headers into packs, and for tests. Define
 *  SR_ASSETS_WRITER_IMPLEMENTATION before including it in exactly one file.
 */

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
 *  sprite's sheet and its image. What no entry names is unnamed in the pack, reached only
 *  through what points to it. A clip entry names one of a written mesh's clips, or is a clip of
 *  its own. Pixmaps are converted to SR_PIXEL_RGB565_SWAPPED: in an SR_PIXEL_XRGB8888 build,
 *  each channel loses its low bits.
 *  @param entries      the assets, each of its type and name once.
 *  @param count        how many there are.
 *  @param allocator    the allocator the pack comes from, and the memory used while writing.
 *  @param[out] pack    the pack, which the caller frees through the allocator; NULL on failure.
 *  @param[out] size    its size in bytes; 0 on failure.
 *  @return false if two entries of a type have the same id, or memory runs out.
 */
bool sr_assets_write(const sr_assets_entry_t* entries, uint32_t count, sr_allocator_t allocator, void** pack, uint32_t* size);

#ifdef  __cplusplus
}
#endif

#endif // SR_ASSETS_WRITER_H_

#if defined(SR_ASSETS_WRITER_IMPLEMENTATION) && !defined(SR_ASSETS_WRITER_IMPLEMENTED_)
#define SR_ASSETS_WRITER_IMPLEMENTED_

#include <stdlib.h>
#include <string.h>

#define SR_ASSETS_WRITER_TYPES 6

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
    sr_assets_writer_list_t objects[SR_ASSETS_WRITER_TYPES];    // const void*: each type's structs, in record order.
    sr_assets_writer_list_t ids[SR_ASSETS_WRITER_TYPES];        // sr_assets_file_id_t.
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
    record->kind = SR_ASSETS_TEXTURE_PIXMAP;
    record->pitch = (uint16_t)(width * 2u);
    record->transparent = sr_assets_writer_565(image->transparent);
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

static int sr_assets_writer_compare(const void* a, const void* b)
{
    const uint32_t x = ((const sr_assets_file_id_t*)a)->hash;
    const uint32_t y = ((const sr_assets_file_id_t*)b)->hash;
    return x < y ? -1 : x > y ? 1 : 0;
}

// Writes the records of every section, and the arrays they point to, into the pack.
static void sr_assets_writer_records(sr_assets_writer_t* writer, const uint32_t* records_offsets)
{
    static const uint32_t record_sizes[SR_ASSETS_WRITER_TYPES] =
    {
        sizeof(sr_assets_file_texture_t), sizeof(sr_assets_file_sheet_t), sizeof(sr_assets_file_sprite_t),
        sizeof(sr_assets_file_material_t), sizeof(sr_assets_file_mesh_t), sizeof(sr_assets_file_clip_t)
    };
    for (uint32_t type = 0; type < SR_ASSETS_WRITER_TYPES; ++type)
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
                record.sprite = (sr_assets_file_sprite_t){ sr_assets_writer_find(writer, SR_ASSETS_TYPE_SHEET, sprite->sheet),
                    { sprite->size[0], sprite->size[1] }, sprite->anchor, sprite->compositing, sr_assets_writer_565(sprite->color) };
                break;
            }
            case SR_ASSETS_TYPE_MATERIAL:
            {
                const sr_3d_material_t* m = (const sr_3d_material_t*)object;
                record.material = (sr_assets_file_material_t){
                    { m->ambient.r, m->ambient.g, m->ambient.b }, { m->diffuse.r, m->diffuse.g, m->diffuse.b },
                    { m->specular.r, m->specular.g, m->specular.b }, m->shininess, m->alpha, m->depth_offset_factor, m->depth_offset_units,
                    sr_assets_writer_find(writer, SR_ASSETS_TYPE_TEXTURE, m->diffuse_map),
                    m->compositing, m->texture_blend, m->texture_wrap, m->shading, m->culling, m->perspective, { 0, 0 } };
                break;
            }
            case SR_ASSETS_TYPE_MESH:
                sr_assets_writer_mesh(writer, (const sr_3d_mesh_t*)object, writer->first_clips[i], &record.mesh);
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
            if (!writer->failed) { memcpy(writer->data + records_offsets[type] + (size_t)i * record_sizes[type], &record, record_sizes[type]); }
        }
    }
}

// Lays the pack out: the header, the sections, their records and ids, then the arrays.
static void sr_assets_writer_layout(sr_assets_writer_t* writer)
{
    static const uint32_t record_sizes[SR_ASSETS_WRITER_TYPES] =
    {
        sizeof(sr_assets_file_texture_t), sizeof(sr_assets_file_sheet_t), sizeof(sr_assets_file_sprite_t),
        sizeof(sr_assets_file_material_t), sizeof(sr_assets_file_mesh_t), sizeof(sr_assets_file_clip_t)
    };
    const uint32_t header = sr_assets_writer_reserve(writer, sizeof(sr_assets_file_header_t));
    SR_UNUSED(header);
    const uint32_t sections = sr_assets_writer_reserve(writer, SR_ASSETS_WRITER_TYPES * sizeof(sr_assets_file_section_t));
    uint32_t records_offsets[SR_ASSETS_WRITER_TYPES];
    for (uint32_t type = 0; type < SR_ASSETS_WRITER_TYPES; ++type)
    {
        const uint32_t count = writer->objects[type].count;
        const uint32_t ids_count = writer->ids[type].count;
        records_offsets[type] = count == 0 ? 0 : sr_assets_writer_reserve(writer, (size_t)count * record_sizes[type]);
        const uint32_t ids = sr_assets_writer_array(writer, writer->ids[type].items, (size_t)ids_count * sizeof(sr_assets_file_id_t));
        if (writer->failed) { return; }
        const sr_assets_file_section_t section = { (uint16_t)type, (uint16_t)record_sizes[type], count, records_offsets[type], ids_count, ids };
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
    file_header.sections_count = SR_ASSETS_WRITER_TYPES;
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
    // and the meshes' materials before the materials' textures.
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

    // The ids, sorted, each once.
    for (uint32_t i = 0; i < count && !writer.failed; ++i)
    {
        const uint32_t type = (uint32_t)entries[i].type;
        assert(type < SR_ASSETS_WRITER_TYPES && entries[i].name != NULL);
        sr_assets_file_id_t* id = (sr_assets_file_id_t*)sr_assets_writer_grow(&writer, &writer.ids[type], sizeof(sr_assets_file_id_t));
        if (id != NULL) { *id = (sr_assets_file_id_t){ sr_assets_hash(entries[i].name), sr_assets_writer_find(&writer, type, entries[i].asset) }; }
    }
    bool written = !writer.failed;
    for (uint32_t type = 0; type < SR_ASSETS_WRITER_TYPES && written; ++type)
    {
        sr_assets_file_id_t* ids = (sr_assets_file_id_t*)writer.ids[type].items;
        if (ids == NULL) { continue; }
        qsort(ids, writer.ids[type].count, sizeof(*ids), sr_assets_writer_compare);
        for (uint32_t i = 1; i < writer.ids[type].count; ++i) { if (ids[i].hash == ids[i - 1].hash) { written = false; } }
    }

    if (written) { sr_assets_writer_layout(&writer); }
    written = written && !writer.failed;
    for (uint32_t type = 0; type < SR_ASSETS_WRITER_TYPES; ++type)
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

#endif // SR_ASSETS_WRITER_IMPLEMENTATION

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
