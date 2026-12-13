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
<NAME>_MESHES(X) lists, X(<mesh>) each, the pack naming each <mesh> after its <mesh>_mesh(), clipless;
or a font as tools/fonts/make_fonts.py writes it, declaring
const sr_font_t* <name>(void). The pack names each mesh and font <name>, and each of a mesh's
clips <name>/<clip> (<NAME>_CLIP_NAMES), in the clips' order, so that the header's clip and bone
enums still index them. IDS gets a #define for each: <PREFIX>_MESH_<NAME>, <PREFIX>_CLIP_<NAME>_<CLIP>
and <PREFIX>_FONT_<NAME>, inside a guard named after IDS's file.

It writes a C program that includes the headers and sr_assets.h with its writer, builds it with
the host's compiler (cc, or CC) in the boards' pixel format, SR_PIXEL_RGB565_SWAPPED, so that the
textures' pixels go in unchanged, and runs it. Run it again when a header changes; commit both outputs.

    tools/assets/make_pack.py --compare PACK HEADER...

checks a pack, such as one MeshExporter.cs's Export Asset Pack wrote, against the headers of
the same meshes and fonts: each, found by its name, must hold what its header does, a mesh's
submeshes' materials, their textures' pixels and its clips included, and a font's glyphs and
image. It prints what differs.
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
        "    for (uint32_t i = 0; i < clips_count && i < mesh->clips_count; ++i)",
        "    {",
        "        const size_t length = strlen(name) + strlen(clip_names[i]) + 2;",
        "        char* clip = (char*)malloc(length);",
        '        snprintf(clip, length, "%s/%s", name, clip_names[i]);',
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
        source += "#undef MAKE_PACK_MESH\n#else\n"
        source += f'    compare_named(assets, "{name}", {name}_mesh());\n'
        source += "#endif\n"
    source += '    printf(differences == 0 ? "the pack matches the headers\\n" : "%u differences\\n", (unsigned)differences);\n'
    source += "    sr_assets_unload(assets);\n    return differences != 0;\n}\n"
    return source


def build_and_run(source_text, headers):
    with tempfile.TemporaryDirectory() as folder:
        source = os.path.join(folder, "make_pack.c")
        with open(source, "w") as f:
            f.write(source_text)
        includes = [f"-I{os.path.join(REPO, path)}" for path in ("lib/backbuffer", "lib/sr_3d", "lib/sr_assets")]
        includes += sorted({f"-I{os.path.dirname(os.path.abspath(h))}" for h in headers})
        binary = os.path.join(folder, "make_pack")
        compiler = os.environ.get("CC", "cc")
        subprocess.run([compiler, "-std=gnu99", "-O1", "-DSR_PIXEL_RGB565_SWAPPED", "-w", *includes, "-o", binary, source, "-lm"], check=True)
        return subprocess.run([binary]).returncode


def main():
    if len(sys.argv) >= 4 and sys.argv[1] == "--compare":
        sys.exit(build_and_run(compare_program(os.path.abspath(sys.argv[2]), sys.argv[3:]), sys.argv[3:]))
    if len(sys.argv) < 5:
        sys.exit(__doc__)
    prefix, pack, ids = sys.argv[1], os.path.abspath(sys.argv[2]), os.path.abspath(sys.argv[3])
    headers = sys.argv[4:]
    os.makedirs(os.path.dirname(pack), exist_ok=True)
    sys.exit(build_and_run(program(prefix, pack, ids, headers), headers))


if __name__ == "__main__":
    main()
