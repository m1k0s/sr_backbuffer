#!/usr/bin/env python3
"""Makes an asset pack (lib/sr_assets) of generated mesh and font headers, with the header of its ids.

    tools/assets/make_pack.py PREFIX PACK IDS HEADER...
    tools/assets/make_pack.py FOREST apps/forest/resources/forest.srpack \\
        apps/forest/forest_assets.h apps/content/meshes/character_male_g.h apps/forest/meshes/*.h
    tools/assets/make_pack.py RUIN_DASH apps/ruin_dash/resources/ruin_dash_fonts.srpack \\
        apps/ruin_dash/ruin_dash_fonts.h apps/content/fonts/minogram_6x10.h \\
        apps/content/fonts/noto_sans_mono_regular_13pt_7b.h apps/content/fonts/font8x8_basic.h

Each HEADER is a mesh as MeshExporter.cs writes it, hand edits kept, <name>_mesh() defined where
<NAME>_IMPLEMENTATION is; or several meshes, as tools/assets/m3g_to_header.py writes them, which
<NAME>_MESHES(X) lists, X(<mesh>) each, the pack naming each <mesh> after its <mesh>_mesh(),
and with them the sprites <NAME>_SPRITES(X) lists, each <sprite> named after its <sprite>_sprite(),
their sheets and images unnamed; or a font as tools/fonts/make_fonts.py writes it, declaring
const sr_font_t* <name>(void). The pack names each mesh and font <name>, and each of a mesh's
clips <name>/<clip> (<NAME>_CLIP_NAMES), in the clips' order, so that the header's clip and bone
enums still index them; the clips of a header of several meshes, which have no names, are
<mesh>/0 and on. IDS gets a #define for each: <PREFIX>_MESH_<NAME>, <PREFIX>_CLIP_<NAME>_<CLIP>,
<PREFIX>_SPRITE_<NAME> and <PREFIX>_FONT_<NAME>, inside a guard named after IDS's file.

It writes a C program that includes the headers and sr_assets.h with its writer, builds it with
the host's compiler (cc, or CC) in the boards' pixel format, SR_PIXEL_RGB565_SWAPPED, so that the
textures' pixels go in unchanged, and runs it. Run it again when a header changes; commit both outputs.

    tools/assets/make_pack.py --compare PACK HEADER...

checks a pack, such as one MeshExporter.cs's Export Asset Pack wrote, against the headers of
the same meshes and fonts: each, found by its name, must hold what its header does, a mesh's
submeshes' materials, their textures' pixels and its clips included, a sprite's sheet and its
image, and a font's glyphs and image. It prints what differs.

    tools/assets/make_pack.py --view PACK PNG [IDS]

draws a pack on a sheet, as a board's pixel format shows it: each mesh lit in a cell, its bounding
box filling it, tipped towards the camera and turned to show its -z side (a Unity export's front)
and its right; each sprite's first frame scaled to a cell; each named texture scaled to a cell;
each font's characters from space to '~'.
Each is labelled with its name and id: names come from IDS, the ids header make_pack.py or
MeshExporter.cs wrote, found beside the pack or in the folder above if not given.

The programs build with the desktop builds' warnings as errors, so a header that an app would
fail to compile fails here too.
"""

import os
import re
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def identifier(name):
    return re.sub(r"[^0-9A-Za-z]", "_", name)


def header_name(header):
    return identifier(os.path.splitext(os.path.basename(header))[0])


def is_font(header):
    """Whether a header is a font: make_fonts.py's declare const sr_font_t* <name>(void)."""
    with open(header) as f:
        return re.search(r"const\s+sr_font_t\s*\*\s*" + header_name(header) + r"\s*\(\s*void\s*\)", f.read()) is not None


def prelude(headers):
    """The libraries, the headers with their data, and an allocator: what both programs start with."""
    lines = [
        "#define SR_BACKBUFFER_IMPLEMENTATION",
        '#include "sr_backbuffer.h"',
        "#define SR_3D_IMPLEMENTATION",
        '#include "sr_3d.h"',
        "#define SR_ASSETS_IMPLEMENTATION",
        "#define SR_ASSETS_WRITER 1",
        '#include "sr_assets.h"',
        "#include <stdio.h>",
        "#include <stdlib.h>",
        "#include <string.h>",
    ]
    for header in headers:
        name = header_name(header)
        lines.append(f"#define {name.upper()}_IMPLEMENTATION")
        lines.append(f'#include "{os.path.abspath(header)}"')
    lines += [
        "static void* allocate(sr_handle_t data, size_t size) { SR_UNUSED(data); return malloc(size); }",
        "static void deallocate(sr_handle_t data, void* p) { SR_UNUSED(data); free(p); }",
    ]
    return lines


def program(prefix, pack, ids, headers):
    guard = header_name(ids).upper() + "_H_"
    lines = prelude(headers) + [
        "static sr_assets_entry_t entries[4096];",
        "static uint32_t count;",
        "static FILE* ids;",
        # The upper-case identifier of a name, for a #define.
        "static void define(const char* kind, const char* name)",
        "{",
        f'    fprintf(ids, "#define {prefix}_%s_", kind);',
        "    for (const char* c = name; *c != 0; ++c)",
        "    {",
        "        const char u = (char)(*c >= 'a' && *c <= 'z' ? *c - 'a' + 'A' : *c);",
        "        fputc((u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') ? u : '_', ids);",
        "    }",
        '    fprintf(ids, " 0x%08xu\\n", (unsigned)sr_assets_hash(name));',
        "}",
        "static void add_mesh(const char* name, const sr_3d_mesh_t* mesh, const char* const* clip_names, uint32_t clips_count)",
        "{",
        "    entries[count++] = (sr_assets_entry_t){ SR_ASSETS_TYPE_MESH, name, mesh };",
        '    define("MESH", name);',
        "    // Clips without names are named by their index.",
        "    for (uint32_t i = 0; i < (clip_names != NULL ? clips_count : mesh->clips_count) && i < mesh->clips_count; ++i)",
        "    {",
        "        char index[12];",
        '        snprintf(index, sizeof(index), "%u", (unsigned)i);',
        "        const char* clip_name = clip_names != NULL ? clip_names[i] : index;",
        "        const size_t length = strlen(name) + strlen(clip_name) + 2;",
        "        char* clip = (char*)malloc(length);",
        '        snprintf(clip, length, "%s/%s", name, clip_name);',
        "        entries[count++] = (sr_assets_entry_t){ SR_ASSETS_TYPE_CLIP, clip, &mesh->clips[i] };",
        '        define("CLIP", clip);',
        "    }",
        "}",
        "int main(void)",
        "{",
        f'    ids = fopen("{ids}", "w");',
        "    if (ids == NULL) { return 1; }",
        '    fprintf(ids, "// The ids of the assets in %s, for sr_assets_get(), as tools/assets/make_pack.py\\n", "' + os.path.basename(pack) + '");',
        '    fprintf(ids, "// writes them: sr_assets_hash() of each asset\'s name.\\n\\n");',
        f'    fprintf(ids, "#ifndef {guard}\\n#define {guard}\\n\\n");',
    ]
    for header in headers:
        name = header_name(header)
        upper = name.upper()
        if is_font(header):
            lines += [
                f'    entries[count++] = (sr_assets_entry_t){{ SR_ASSETS_TYPE_FONT, "{name}", {name}() }};',
                f'    define("FONT", "{name}");',
            ]
            continue
        lines += [
            "    {",
            f"#if defined({upper}_MESHES)",
            "#define MAKE_PACK_MESH(mesh) add_mesh(#mesh, mesh##_mesh(), NULL, 0);",
            f"        {upper}_MESHES(MAKE_PACK_MESH)",
            "#undef MAKE_PACK_MESH",
            f"#if defined({upper}_SPRITES)",
            "#define MAKE_PACK_SPRITE(sprite) entries[count++] = (sr_assets_entry_t){ SR_ASSETS_TYPE_SPRITE, #sprite, sprite##_sprite() }; define(\"SPRITE\", #sprite);",
            f"        {upper}_SPRITES(MAKE_PACK_SPRITE)",
            "#undef MAKE_PACK_SPRITE",
            "#endif",
            f"#elif defined({upper}_CLIP_NAMES)",
            f"        static const char* const clip_names[] = {{ {upper}_CLIP_NAMES }};",
            f'        add_mesh("{name}", {name}_mesh(), clip_names, sizeof(clip_names) / sizeof(*clip_names));',
            "#else",
            f'        add_mesh("{name}", {name}_mesh(), NULL, 0);',
            "#endif",
            "    }",
        ]
    lines += [
        f'    fprintf(ids, "\\n#endif // {guard}\\n");',
        "    fclose(ids);",
        "    const sr_allocator_t allocator = { .allocate = allocate, .free = deallocate };",
        "    void* pack;",
        "    uint32_t size;",
        '    if (!sr_assets_write(entries, count, allocator, &pack, &size)) { fprintf(stderr, "make_pack: two assets have the same id\\n"); return 1; }',
        "    sr_assets_t* assets = sr_assets_load(pack, size, allocator);",
        '    if (assets == NULL) { fprintf(stderr, "make_pack: the pack doesn\'t load\\n"); return 1; }',
        "    sr_assets_unload(assets);",
        f'    FILE* out = fopen("{pack}", "wb");',
        "    if (out == NULL || fwrite(pack, 1, size, out) != size || fclose(out) != 0) { return 1; }",
        '    printf("%u assets, %u bytes\\n", (unsigned)count, (unsigned)size);',
        "    return 0;",
        "}",
    ]
    return "\n".join(lines) + "\n"


COMPARE = r"""
static uint32_t differences;
static void differ(const char* mesh, const char* what)
{
    printf("%s: %s differs\n", mesh, what);
    ++differences;
}
static bool same(const void* a, const void* b, size_t n)
{
    return n == 0 || (a == NULL && b == NULL) || (a != NULL && b != NULL && memcmp(a, b, n) == 0);
}
static void compare_texture(const char* name, const sr_backbuffer_t* a, const sr_backbuffer_t* b)
{
    if ((a == NULL) != (b == NULL)) { differ(name, "a material's texture"); return; }
    if (a == NULL) { return; }
    // An opaque pixmap's key isn't drawn with, so only a keyed one's is compared.
    if (a->width != b->width || a->height != b->height || ((a->type & sr_backbuffer_type_keyed) != 0 && a->key != b->key)) { differ(name, "a texture's size or key"); return; }
    // A row's bytes: a pixmap's pixels, or an LSB bitmap's bits, a byte for each 8.
    const size_t row = (a->type & sr_backbuffer_type_bitmap) != 0 ? (a->width + 7u) / 8u : a->width * sizeof(sr_pixel_t);
    if (a->type != b->type) { differ(name, "a texture's kind"); return; }
    for (uint32_t y = 0; y < a->height; ++y)
    {
        if (memcmp(a->buffer + y * a->pitch, b->buffer + y * b->pitch, row) != 0) { differ(name, "a texture's pixels"); return; }
    }
}
static void compare_font(const char* name, const sr_font_t* a, const sr_font_t* b)
{
    if (a->format != b->format || a->first != b->first || a->last != b->last || a->y_advance != b->y_advance || a->baseline != b->baseline) { differ(name, "the font's range or metrics"); return; }
    const uint32_t count = (uint32_t)a->last - a->first + 1u;
    if (memcmp(a->glyphs, b->glyphs, count * sizeof(sr_glyph_t)) != 0) { differ(name, "the glyphs"); return; }
    if (a->format != sr_font_concat_bitmaps) { compare_texture(name, (const sr_backbuffer_t*)a->data, (const sr_backbuffer_t*)b->data); return; }
    for (uint32_t i = 0; i < count; ++i)
    {
        const sr_glyph_t* g = &a->glyphs[i];
        if (!same((const uint8_t*)a->data + g->x, (const uint8_t*)b->data + g->x, ((size_t)g->width * g->height + 7u) / 8u)) { differ(name, "a glyph's bits"); return; }
    }
}
static void compare(const char* name, const sr_3d_mesh_t* a, const sr_3d_mesh_t* b)
{
    const size_t v = a->vertices_count;
    if (a->vertices_count != b->vertices_count) { differ(name, "vertices_count"); return; }
    if (a->positions_range_log2 != b->positions_range_log2 || memcmp(a->positions_center, b->positions_center, sizeof(a->positions_center)) != 0) { differ(name, "the positions' range or centre"); }
    if (memcmp(a->positions_extents, b->positions_extents, sizeof(a->positions_extents)) != 0) { differ(name, "positions_extents"); }
    if (!same(a->positions, b->positions, v * 6)) { differ(name, "positions"); }
    if (!same(a->normals, b->normals, v * 3)) { differ(name, "normals"); }
    if (!same(a->texcoords0, b->texcoords0, v * 4) || a->texcoords0_scale != b->texcoords0_scale) { differ(name, "texcoords0"); }
    if (a->colors_count != b->colors_count || !same(a->colors, b->colors, a->colors_count * 4u)) { differ(name, "colors"); }
    if (!same(a->vertex_colors, b->vertex_colors, v) || memcmp(a->color, b->color, 4) != 0) { differ(name, "vertex_colors or color"); }
    if (a->submeshes_count != b->submeshes_count) { differ(name, "submeshes_count"); return; }
    for (uint32_t i = 0; i < a->submeshes_count; ++i)
    {
        const sr_3d_submesh_t* s = &a->submeshes[i];
        const sr_3d_submesh_t* t = &b->submeshes[i];
        if (s->strips_count != t->strips_count || s->strip_lengths_count != t->strip_lengths_count ||
            !same(s->strips, t->strips, s->strips_count * 2u) || !same(s->strip_lengths, t->strip_lengths, s->strip_lengths_count * 2u) ||
            !same(s->triangle_colors, t->triangle_colors, (size_t)s->strips_count - 2u * s->strip_lengths_count))
        {
            differ(name, "a submesh's strips");
        }
        if ((s->material == NULL) != (t->material == NULL)) { differ(name, "a submesh's material"); continue; }
        if (s->material == NULL) { continue; }
        sr_3d_material_t m = *s->material, n = *t->material;
        compare_texture(name, m.diffuse_map, n.diffuse_map);
        m.diffuse_map = n.diffuse_map = NULL;
        if (memcmp(&m, &n, sizeof(m)) != 0) { differ(name, "a submesh's material"); }
    }
    if ((a->skin == NULL) != (b->skin == NULL)) { differ(name, "skin"); }
    else if (a->skin != NULL)
    {
        const sr_3d_skin_t* s = a->skin;
        const sr_3d_skin_t* t = b->skin;
        if (s->rigid_count != t->rigid_count || s->frames_count != t->frames_count || s->bones_count != t->bones_count ||
            !same(s->vertices, t->vertices, v * 3) || !same(s->frames, t->frames, (size_t)s->frames_count * s->bones_count * SR_3D_SKIN_BONE_SIZE * 2u))
        {
            differ(name, "skin");
        }
    }
    if (a->clips_count != b->clips_count) { differ(name, "clips_count"); return; }
    for (uint32_t i = 0; i < a->clips_count; ++i)
    {
        const sr_3d_animation_clip_t* c = &a->clips[i];
        const sr_3d_animation_clip_t* d = &b->clips[i];
        if (c->frames_per_second != d->frames_per_second || c->first_frame != d->first_frame || c->frames_count != d->frames_count ||
            c->loops != d->loops || !same(c->frame_times, d->frame_times, ((size_t)c->frames_count + (c->loops ? 1u : 0u)) * 4u))
        {
            differ(name, "a clip");
        }
    }
}
static void compare_sprite(const sr_assets_t* assets, const char* name, const sr_3d_sprite_t* sprite)
{
    const sr_3d_sprite_t* packed = (const sr_3d_sprite_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SPRITE, sr_assets_hash(name));
    if (packed == NULL) { differ(name, "presence"); return; }
    if (memcmp(packed->size, sprite->size, sizeof(sprite->size)) != 0 || packed->anchor != sprite->anchor ||
        packed->compositing != sprite->compositing || packed->color != sprite->color || packed->layer != sprite->layer)
    {
        differ(name, "the sprite");
    }
    sr_sprite_sheet_t a = *sprite->sheet, b = *packed->sheet;
    compare_texture(name, a.image, b.image);
    a.image = b.image = NULL;
    if (memcmp(&a, &b, sizeof(a)) != 0) { differ(name, "the sprite's sheet"); }
}
static void compare_named(const sr_assets_t* assets, const char* name, const sr_3d_mesh_t* mesh)
{
    const sr_3d_mesh_t* packed = (const sr_3d_mesh_t*)sr_assets_get(assets, SR_ASSETS_TYPE_MESH, sr_assets_hash(name));
    if (packed == NULL) { differ(name, "presence"); } else { compare(name, mesh, packed); }
}
"""


def compare_program(pack, headers):
    source = "\n".join(prelude(headers)) + COMPARE
    source += "int main(void)\n{\n"
    source += f'    FILE* in = fopen("{pack}", "rb");\n'
    source += '    if (in == NULL) { fprintf(stderr, "make_pack: no pack\\n"); return 1; }\n'
    source += "    fseek(in, 0, SEEK_END);\n    const long size = ftell(in);\n    fseek(in, 0, SEEK_SET);\n"
    source += "    uint8_t* data = (uint8_t*)malloc((size_t)size);\n"
    source += "    if (data == NULL || fread(data, 1, (size_t)size, in) != (size_t)size) { return 1; }\n    fclose(in);\n"
    source += "    const sr_allocator_t allocator = { .allocate = allocate, .free = deallocate };\n"
    source += "    sr_assets_t* assets = sr_assets_load(data, (uint32_t)size, allocator);\n"
    source += '    if (assets == NULL) { printf("the pack doesn\'t load\\n"); return 1; }\n'
    for header in headers:
        name = header_name(header)
        if is_font(header):
            source += "    {\n"
            source += f'        const sr_font_t* packed = (const sr_font_t*)sr_assets_get(assets, SR_ASSETS_TYPE_FONT, sr_assets_hash("{name}"));\n'
            source += f'        if (packed == NULL) {{ differ("{name}", "presence"); }} else {{ compare_font("{name}", {name}(), packed); }}\n'
            source += "    }\n"
            continue
        source += f"#if defined({name.upper()}_MESHES)\n"
        source += "#define MAKE_PACK_MESH(mesh) compare_named(assets, #mesh, mesh##_mesh());\n"
        source += f"    {name.upper()}_MESHES(MAKE_PACK_MESH)\n"
        source += "#undef MAKE_PACK_MESH\n"
        source += f"#if defined({name.upper()}_SPRITES)\n"
        source += "#define MAKE_PACK_SPRITE(sprite) compare_sprite(assets, #sprite, sprite##_sprite());\n"
        source += f"    {name.upper()}_SPRITES(MAKE_PACK_SPRITE)\n"
        source += "#undef MAKE_PACK_SPRITE\n#endif\n#else\n"
        source += f'    compare_named(assets, "{name}", {name}_mesh());\n'
        source += "#endif\n"
    source += '    printf(differences == 0 ? "the pack matches the headers\\n" : "%u differences\\n", (unsigned)differences);\n'
    source += "    sr_assets_unload(assets);\n    return differences != 0;\n}\n"
    return source


VIEW = r"""
#include "noto_sans_regular_8pt_7b.h"
#define CELL 192
#define COLUMNS 5
#define MARGIN 8
static const sr_pixel_t background = sr_pack_pixel(40, 44, 52);
static const sr_pixel_t panel = sr_pack_pixel(28, 31, 38);
static const sr_pixel_t ink = sr_pack_pixel(200, 204, 212);
static const sr_pixel_t faint = sr_pack_pixel(130, 136, 148);
static const sr_font_t* label_font;
static int32_t label;     // The height under a cell for its three lines of label.

static void view_text(sr_backbuffer_t* sheet, const sr_font_t* font, const char* text, int32_t x, int32_t top, sr_pixel_t color)
{
    sr_draw_text(sheet, SR_CLIP_CHECKED_NONE, (uint32_t)strlen(text), text, (int16_t)x, (int16_t)(top + font->baseline), 0, 0, font, color);
}
// An asset's name in the ids header, or "?".
static const char* view_name(uint32_t hash)
{
    for (uint32_t i = 0; i < sizeof(names) / sizeof(*names); ++i)
    {
        if (names[i].hash == hash) { return names[i].name; }
    }
    return "?";
}
// A cell's label: its name, its id and what it holds.
static void view_label(sr_backbuffer_t* sheet, int32_t x, int32_t y, uint32_t hash, const char* more, const char* holds)
{
    char id[48];
    snprintf(id, sizeof(id), "0x%08x%s", (unsigned)hash, more);
    view_text(sheet, label_font, view_name(hash), x, y, ink);
    view_text(sheet, label_font, id, x, y + label_font->y_advance, faint);
    view_text(sheet, label_font, holds, x, y + label_font->y_advance * 2, faint);
}
// The named assets of a type: those in the ids header first, in its order, then the others.
static uint32_t view_list(const sr_assets_t* assets, sr_assets_type_t type, uint32_t* hashes)
{
    uint32_t count = 0;
    for (uint32_t i = 0; i < sizeof(names) / sizeof(*names); ++i)
    {
        if (names[i].hash != 0 && sr_assets_get(assets, type, names[i].hash) != NULL) { hashes[count++] = names[i].hash; }
    }
    const sr_assets_section_t* section = &assets->sections[type];
    for (uint32_t i = 0; i < section->ids_count; ++i)
    {
        const uint32_t hash = section->ids[i].hash;
        bool listed = false;
        for (uint32_t j = 0; j < count; ++j) { listed = listed || hashes[j] == hash; }
        if (!listed) { hashes[count++] = hash; }
    }
    return count;
}
// A mesh in a cell, its bounding box filling the view, tipped towards the camera and turned to show
// its front and its right.
static void view_mesh(sr_backbuffer_t* cell, sr_3d_z_buffer_t* z_buffer, const sr_3d_mesh_t* packed)
{
    sr_3d_mesh_t mesh = *packed;
    if (mesh.positions_extents[0] == 0 && mesh.positions_extents[1] == 0 && mesh.positions_extents[2] == 0) { sr_3d_mesh_compute_extents(&mesh); }
    // The box's half-diagonal, worked out relative to its largest half-size so that the squares
    // stay under 3.
    sr_fixed_t largest = mesh.positions_extents[0];
    largest = mesh.positions_extents[1] > largest ? mesh.positions_extents[1] : largest;
    largest = mesh.positions_extents[2] > largest ? mesh.positions_extents[2] : largest;
    largest = largest > SR_FIXED_1 / 64 ? largest : SR_FIXED_1 / 64;
    sr_fixed_t squares = 0;
    for (uint32_t i = 0; i < 3; ++i)
    {
        const sr_fixed_t ratio = SR_FIXED_DIV(mesh.positions_extents[i], largest);
        squares += SR_FIXED_MUL(ratio, ratio);
    }
    const sr_fixed_t radius = SR_FIXED_MUL(largest, SR_FIXED_MUL(squares, sr_maths_reciprocal_sqrt(squares)));
    sr_3d_camera_t camera;
    camera.half_width = SR_INT32_TO_FIXED(cell->width) / 2;
    camera.half_height = SR_INT32_TO_FIXED(cell->height) / 2;
    // 40 degrees fits a sphere of the radius at 2.92 times it.
    const sr_fixed_t distance = radius * 3;
    sr_3d_perspective_init(&camera.projection, SR_INT32_TO_FIXED(40), SR_FIXED_DIV(camera.half_width, camera.half_height), distance - radius - radius / 8, distance + radius + radius / 8);
    sr_3d_transform_identity(&camera.transform);
    sr_3d_transform_translate(&camera.transform, 0, 0, distance);
    sr_3d_light_t light;
    light.color.r = light.color.g = light.color.b = SR_FIXED_1;
    const sr_fixed_t eye[3] = { SR_INT32_TO_FIXED(-1), SR_INT32_TO_FIXED(2), SR_INT32_TO_FIXED(4) };
    const sr_fixed_t target[3] = { 0, 0, 0 };
    const sr_fixed_t up[3] = { 0, SR_FIXED_1, 0 };
    sr_3d_transform_look_at(&light.transform, eye, target, up);
    sr_fixed_t tilt_sin, tilt_cos, turn_sin, turn_cos;
    sr_maths_trig(SR_INT32_TO_FIXED(20), &tilt_sin, &tilt_cos);
    sr_maths_trig(SR_INT32_TO_FIXED(215), &turn_sin, &turn_cos);
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    sr_3d_transform_rotate_x(&model, tilt_sin, tilt_cos);
    sr_3d_transform_rotate_y(&model, turn_sin, turn_cos);
    sr_3d_transform_translate(&model, -mesh.positions_center[0], -mesh.positions_center[1], -mesh.positions_center[2]);
    sr_3d_clear(cell, z_buffer, panel);
    sr_3d_draw_mesh(cell, z_buffer, &camera, &light, &mesh, NULL, &model);
}
static uint32_t view_rows(uint32_t count) { return (count + COLUMNS - 1u) / COLUMNS; }
// The printable characters a font has, from space to '~'.
static uint32_t view_characters(const sr_font_t* font, char* text)
{
    uint32_t length = 0;
    for (uint32_t c = 32; c <= 126; ++c)
    {
        if (c >= font->first && c <= font->last) { text[length++] = (char)c; }
    }
    text[length] = 0;
    return length;
}
int main(int argc, char** argv)
{
    if (argc != 3) { return 1; }
    FILE* in = fopen(argv[1], "rb");
    if (in == NULL) { fprintf(stderr, "make_pack: no pack\n"); return 1; }
    fseek(in, 0, SEEK_END);
    const long size = ftell(in);
    fseek(in, 0, SEEK_SET);
    uint8_t* data = (uint8_t*)malloc((size_t)size);
    if (data == NULL || fread(data, 1, (size_t)size, in) != (size_t)size) { return 1; }
    fclose(in);
    const sr_allocator_t allocator = { .allocate = allocate, .free = deallocate };
    sr_assets_t* assets = sr_assets_load(data, (uint32_t)size, allocator);
    if (assets == NULL) { fprintf(stderr, "make_pack: the pack doesn't load\n"); return 1; }
    label_font = noto_sans_regular_8pt_7b();
    label = label_font->y_advance * 3 + 2;

    uint32_t* meshes = (uint32_t*)malloc(sizeof(uint32_t) * (assets->sections[SR_ASSETS_TYPE_MESH].ids_count + 1u));
    uint32_t* sprites = (uint32_t*)malloc(sizeof(uint32_t) * (assets->sections[SR_ASSETS_TYPE_SPRITE].ids_count + 1u));
    uint32_t* textures = (uint32_t*)malloc(sizeof(uint32_t) * (assets->sections[SR_ASSETS_TYPE_TEXTURE].ids_count + 1u));
    uint32_t* fonts = (uint32_t*)malloc(sizeof(uint32_t) * (assets->sections[SR_ASSETS_TYPE_FONT].ids_count + 1u));
    const uint32_t meshes_count = view_list(assets, SR_ASSETS_TYPE_MESH, meshes);
    const uint32_t sprites_count = view_list(assets, SR_ASSETS_TYPE_SPRITE, sprites);
    const uint32_t textures_count = view_list(assets, SR_ASSETS_TYPE_TEXTURE, textures);
    const uint32_t fonts_count = view_list(assets, SR_ASSETS_TYPE_FONT, fonts);

    // A heading, the meshes', sprites' and textures' cells, then a row for each font, tall enough for its
    // characters wrapped to the sheet's width.
    const int32_t width = MARGIN + COLUMNS * (CELL + MARGIN);
    const int32_t heading = MARGIN + label_font->y_advance * 2;
    int32_t height = heading + (int32_t)(view_rows(meshes_count) + view_rows(sprites_count) + view_rows(textures_count)) * (CELL + label + MARGIN);
    char characters[128];
    for (uint32_t i = 0; i < fonts_count; ++i)
    {
        const sr_font_t* font = (const sr_font_t*)sr_assets_get(assets, SR_ASSETS_TYPE_FONT, fonts[i]);
        int16_t w, h;
        sr_font_text_size(font, view_characters(font, characters), characters, &w, &h);
        const int32_t lines = w / (width - 2 * MARGIN) + 1;
        height += label_font->y_advance + lines * font->y_advance + MARGIN * 2;
    }
    sr_pixel_t* pixels = (sr_pixel_t*)calloc((size_t)width * (size_t)height, sizeof(sr_pixel_t));
    sr_backbuffer_t* sheet = sr_pixmap_create((uint16_t)width, (uint16_t)height, (uint8_t*)pixels, allocator, allocator);
    sr_3d_z_buffer_t* z_buffer = sr_3d_z_buffer_create(CELL, CELL, allocator);
    if (pixels == NULL || sheet == NULL || z_buffer == NULL) { return 1; }
    sr_clear(sheet, background);

    char line[256];
    const char* slash = strrchr(argv[1], '/');
    snprintf(line, sizeof(line), "%s: %u bytes, %u meshes, %u sprites, %u textures, %u fonts", slash != NULL ? slash + 1 : argv[1], (unsigned)size,
             (unsigned)meshes_count, (unsigned)sprites_count, (unsigned)textures_count, (unsigned)fonts_count);
    view_text(sheet, label_font, line, MARGIN, MARGIN / 2, ink);

    int32_t top = heading;
    for (uint32_t i = 0; i < meshes_count; ++i)
    {
        const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)sr_assets_get(assets, SR_ASSETS_TYPE_MESH, meshes[i]);
        const int32_t x = MARGIN + (int32_t)(i % COLUMNS) * (CELL + MARGIN);
        const int32_t y = top + (int32_t)(i / COLUMNS) * (CELL + label + MARGIN);
        sr_backbuffer_t* cell = sr_pixmap_create(CELL, CELL, (uint8_t*)&pixels[y * width + x], allocator, allocator);
        cell->pitch = (uint16_t)(width * (int32_t)sizeof(sr_pixel_t));
        view_mesh(cell, z_buffer, mesh);
        sr_backbuffer_destroy(cell);
        uint32_t triangles = 0;
        for (uint32_t s = 0; s < mesh->submeshes_count; ++s)
        {
            triangles += (uint32_t)mesh->submeshes[s].strips_count - 2u * mesh->submeshes[s].strip_lengths_count;
        }
        // The skin and clips after the id; then vertices, normals, texture coordinates if any, and
        // triangles.
        char more[32] = "";
        if (mesh->skin != NULL) { snprintf(more, sizeof(more), "  skin, %u clips", (unsigned)mesh->clips_count); }
        char uvs[16] = "";
        if (mesh->texcoords0 != NULL) { snprintf(uvs, sizeof(uvs), " %uuv", (unsigned)mesh->vertices_count); }
        snprintf(line, sizeof(line), "%uv %un%s %u tris", (unsigned)mesh->vertices_count, mesh->normals != NULL ? (unsigned)mesh->vertices_count : 0u, uvs, (unsigned)triangles);
        view_label(sheet, x, y + CELL + 1, meshes[i], more, line);
    }
    top += (int32_t)view_rows(meshes_count) * (CELL + label + MARGIN);

    for (uint32_t i = 0; i < sprites_count; ++i)
    {
        const sr_3d_sprite_t* sprite = (const sr_3d_sprite_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SPRITE, sprites[i]);
        const sr_sprite_sheet_t* sprite_sheet = sprite->sheet;
        const sr_backbuffer_t* image = sprite_sheet->image;
        const int32_t x = MARGIN + (int32_t)(i % COLUMNS) * (CELL + MARGIN);
        const int32_t y = top + (int32_t)(i / COLUMNS) * (CELL + label + MARGIN);
        // Its first frame scaled to fit, keeping its shape.
        const int32_t frame_w = sprite_sheet->w != 0 ? sprite_sheet->w : image->scissor_x1 - image->scissor_x0 + 1;
        const int32_t frame_h = sprite_sheet->w != 0 ? sprite_sheet->h : image->scissor_y1 - image->scissor_y0 + 1;
        int32_t w = CELL, h = CELL;
        if (frame_w > frame_h) { h = CELL * frame_h / frame_w; } else { w = CELL * frame_w / frame_h; }
        sr_fill_rect(sheet, SR_CLIP_CHECKED_NONE, (int16_t)x, (int16_t)y, CELL, CELL, panel);
        sr_draw_sprite(sheet, SR_CLIP_CHECKED_NONE, (int16_t)(x + (CELL - w) / 2), (int16_t)(y + (CELL - h) / 2), sprite_sheet, 0,
                       .w = (int16_t)(w > 0 ? w : 1), .h = (int16_t)(h > 0 ? h : 1), .color = sprite->color);
        // Its size in world units, or unscaled; then its frame's size and how it composites.
        char more[32] = "  unscaled";
        if (sprite->size[0] != 0 || sprite->size[1] != 0)
        {
            snprintf(more, sizeof(more), "  %d.%02d x %d.%02d", (int)(sprite->size[0] >> SR_FIXED_SHIFT), (int)((sprite->size[0] & (SR_FIXED_1 - 1)) * 100 >> SR_FIXED_SHIFT),
                     (int)(sprite->size[1] >> SR_FIXED_SHIFT), (int)((sprite->size[1] & (SR_FIXED_1 - 1)) * 100 >> SR_FIXED_SHIFT));
        }
        const char* kind = (image->type & sr_backbuffer_type_alpha) != 0 ? ", alpha" : (image->type & sr_backbuffer_type_keyed) != 0 ? ", keyed" : "";
        snprintf(line, sizeof(line), "%d x %d%s%s%s", (int)frame_w, (int)frame_h, kind, (sprite->compositing & SR_3D_BLEND_ADD) != 0 ? ", add" : "",
                 (sprite->compositing & SR_3D_DEPTH_WRITE_OFF) != 0 ? ", no depth write" : "");
        view_label(sheet, x, y + CELL + 1, sprites[i], more, line);
    }
    top += (int32_t)view_rows(sprites_count) * (CELL + label + MARGIN);

    for (uint32_t i = 0; i < textures_count; ++i)
    {
        sr_backbuffer_t* texture = (sr_backbuffer_t*)sr_assets_get(assets, SR_ASSETS_TYPE_TEXTURE, textures[i]);
        const int32_t x = MARGIN + (int32_t)(i % COLUMNS) * (CELL + MARGIN);
        const int32_t y = top + (int32_t)(i / COLUMNS) * (CELL + label + MARGIN);
        // Scaled to fit, keeping its shape.
        int32_t w = CELL, h = CELL;
        if (texture->width > texture->height) { h = CELL * texture->height / texture->width; } else { w = CELL * texture->width / texture->height; }
        sr_fill_rect(sheet, SR_CLIP_CHECKED_NONE, (int16_t)x, (int16_t)y, CELL, CELL, panel);
        sr_draw_image(sheet, SR_CLIP_CHECKED_NONE, (int16_t)(x + (CELL - w) / 2), (int16_t)(y + (CELL - h) / 2), (int16_t)(w > 0 ? w : 1), (int16_t)(h > 0 ? h : 1), texture, ink);
        snprintf(line, sizeof(line), "%u x %u%s", (unsigned)texture->width, (unsigned)texture->height, (texture->type & sr_backbuffer_type_keyed) != 0 ? ", keyed" : "");
        view_label(sheet, x, y + CELL + 1, textures[i], "", line);
    }
    top += (int32_t)view_rows(textures_count) * (CELL + label + MARGIN);

    for (uint32_t i = 0; i < fonts_count; ++i)
    {
        const sr_font_t* font = (const sr_font_t*)sr_assets_get(assets, SR_ASSETS_TYPE_FONT, fonts[i]);
        snprintf(line, sizeof(line), "%s, 0x%08x: %u to %u, %u apart", view_name(fonts[i]), (unsigned)fonts[i], (unsigned)font->first, (unsigned)font->last, (unsigned)font->y_advance);
        view_text(sheet, label_font, line, MARGIN, top, faint);
        top += label_font->y_advance + MARGIN / 2;
        // Its characters, as many to a line as fit.
        const uint32_t length = view_characters(font, characters);
        uint32_t first = 0;
        while (first < length)
        {
            uint32_t count = 1;
            int16_t w, h;
            while (first + count < length)
            {
                sr_font_text_size(font, count + 1u, characters + first, &w, &h);
                if (w > width - 2 * MARGIN) { break; }
                ++count;
            }
            sr_draw_text(sheet, SR_CLIP_CHECKED_NONE, count, characters + first, MARGIN, (int16_t)(top + font->baseline), 0, 0, font, ink);
            top += font->y_advance;
            first += count;
        }
        top += MARGIN + MARGIN / 2;
    }

    FILE* out = fopen(argv[2], "wb");
    if (out == NULL) { return 1; }
    fprintf(out, "P6\n%d %d\n255\n", (int)width, (int)height);
    for (int32_t p = 0; p < width * height; ++p)
    {
        uint8_t rgb[3];
        sr_unpack_pixel(pixels[p], &rgb[0], &rgb[1], &rgb[2]);
        fwrite(rgb, 1, 3, out);
    }
    fclose(out);
    sr_3d_z_buffer_destroy(z_buffer);
    sr_backbuffer_destroy(sheet);
    sr_assets_unload(assets);
    printf("%u meshes, %u sprites, %u textures, %u fonts\n", (unsigned)meshes_count, (unsigned)sprites_count, (unsigned)textures_count, (unsigned)fonts_count);
    return 0;
}
#define NOTO_SANS_REGULAR_8PT_7B_IMPLEMENTATION
#include "noto_sans_regular_8pt_7b.h"
"""


def find_ids(pack):
    """The ids header of a pack, in its folder or the one above: the header whose first line is the
    one make_pack.py and MeshExporter.cs start it with, naming the pack."""
    first = f"// The ids of the assets in {os.path.basename(pack)},"
    folder = os.path.dirname(os.path.abspath(pack))
    for where in (folder, os.path.dirname(folder)):
        for name in sorted(os.listdir(where)):
            if name.endswith(".h"):
                with open(os.path.join(where, name), errors="replace") as f:
                    if f.readline().startswith(first):
                        return os.path.join(where, name)
    return None


def view(pack, png, ids):
    """Draws a pack's meshes, sprites, named textures and fonts on a sheet, written as a PNG. Names come from
    an ids header that make_pack.py or MeshExporter.cs wrote, if given; otherwise ids stand for them."""
    if ids is None:
        ids = find_ids(pack)
        if ids is not None:
            print(f"names from {os.path.relpath(ids)}", flush=True)
    names = []
    if ids is not None:
        with open(ids) as f:
            for define, value in re.findall(r"#define\s+(\w+)\s+0x([0-9a-fA-F]{8})u", f.read()):
                names.append((int(value, 16), define))
        # Without the prefix and the kind they all share, which is up to the first _MESH_ and so on.
        kinds = re.compile(r"^.*?_(MESH|TEXTURE|FONT|MATERIAL|CLIP|SHEET|SPRITE)_")
        names = [(value, kinds.sub("", define).lower()) for value, define in names]
    table = ", ".join(f'{{ 0x{value:08x}u, "{name}" }}' for value, name in names) or '{ 0, "" }'
    source = "\n".join(prelude([])) + "\ntypedef struct { uint32_t hash; const char* name; } view_name_t;\n"
    source += f"static const view_name_t names[] = {{ {table} }};\n" + VIEW
    sys.path.insert(0, os.path.join(REPO, "tools/check"))
    from compare import read_ppm, write_png
    with tempfile.TemporaryDirectory() as folder:
        ppm = os.path.join(folder, "view.ppm")
        result = build_and_run(source, [], [os.path.abspath(pack), ppm])
        if result == 0:
            write_png(png, *read_ppm(ppm))
        return result


def warnings():
    """The desktop builds' warnings (platforms/desktop/build_flags.txt), as errors: the headers are
    generated, and an app compiles them with these."""
    with open(os.path.join(REPO, "platforms/desktop/build_flags.txt")) as f:
        flags = [line.strip() for line in f if line.startswith("-W")]
    return ["-Wall", "-Wextra", "-Werror", *flags]


def build_and_run(source_text, headers, arguments=()):
    with tempfile.TemporaryDirectory() as folder:
        source = os.path.join(folder, "make_pack.c")
        with open(source, "w") as f:
            f.write(source_text)
        includes = [f"-I{os.path.join(REPO, path)}" for path in ("lib/backbuffer", "lib/sr_3d", "lib/sr_3d_scene", "lib/sr_assets", "apps/content/fonts")]
        includes += sorted({f"-I{os.path.dirname(os.path.abspath(h))}" for h in headers})
        binary = os.path.join(folder, "make_pack")
        compiler = os.environ.get("CC", "cc")
        if subprocess.run([compiler, "-std=gnu99", "-O1", "-DSR_PIXEL_RGB565_SWAPPED", *warnings(), *includes, "-o", binary, source]).returncode != 0:
            sys.exit("make_pack: the headers don't compile cleanly")
        return subprocess.run([binary, *arguments]).returncode


def main():
    if len(sys.argv) in (4, 5) and sys.argv[1] == "--view":
        sys.exit(view(sys.argv[2], sys.argv[3], sys.argv[4] if len(sys.argv) == 5 else None))
    if len(sys.argv) >= 4 and sys.argv[1] == "--compare":
        sys.exit(build_and_run(compare_program(os.path.abspath(sys.argv[2]), sys.argv[3:]), sys.argv[3:]))
    if len(sys.argv) < 5:
        sys.exit(__doc__)
    prefix, pack, ids = sys.argv[1], os.path.abspath(sys.argv[2]), os.path.abspath(sys.argv[3])
    headers = sys.argv[4:]
    os.makedirs(os.path.dirname(pack), exist_ok=True)
    sys.exit(build_and_run(program(prefix, pack, ids, headers), headers))


if __name__ == "__main__":
    # Each line as it comes, into a pipe or a file too, for whoever follows the output.
    sys.stdout.reconfigure(line_buffering=True)
    main()
