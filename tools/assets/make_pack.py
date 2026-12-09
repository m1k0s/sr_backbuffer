#!/usr/bin/env python3
"""Makes an asset pack (lib/sr_assets) of generated mesh headers, with the header of its ids.

    tools/assets/make_pack.py PREFIX PACK IDS HEADER...
    tools/assets/make_pack.py RUIN_DASH apps/ruin_dash/resources/ruin_dash.srpack \\
        apps/ruin_dash/ruin_dash_assets.h apps/content/meshes/character_male_g.h apps/ruin_dash/meshes/*.h

Each HEADER is a mesh as MeshExporter.cs writes it, hand edits kept: <name>_mesh() defined where
<NAME>_IMPLEMENTATION is. The pack names each mesh <name> and each of its clips <name>/<clip>
(<NAME>_CLIP_NAMES), in the clips' order, so that the header's clip and bone enums still index
them. IDS gets a #define for each: <PREFIX>_MESH_<NAME> and <PREFIX>_CLIP_<NAME>_<CLIP>.

It writes a C program that includes the headers and sr_assets_writer.h, builds it with the host's
compiler (cc, or CC) in the boards' pixel format, SR_PIXEL_RGB565_SWAPPED, so that the textures'
pixels go in unchanged, and runs it. Run it again when a header changes; commit both outputs.
"""

import os
import re
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def identifier(name):
    return re.sub(r"[^0-9A-Za-z]", "_", name)


def program(prefix, pack, ids, headers):
    lines = [
        "#define SR_BACKBUFFER_IMPLEMENTATION",
        '#include "sr_backbuffer.h"',
        "#define SR_3D_IMPLEMENTATION",
        '#include "sr_3d.h"',
        "#define SR_ASSETS_IMPLEMENTATION",
        '#include "sr_assets.h"',
        "#define SR_ASSETS_WRITER_IMPLEMENTATION",
        '#include "sr_assets_writer.h"',
        "#include <stdio.h>",
        "#include <stdlib.h>",
        "#include <string.h>",
    ]
    names = []
    for header in headers:
        name = identifier(os.path.splitext(os.path.basename(header))[0])
        names.append(name)
        lines.append(f"#define {name.upper()}_IMPLEMENTATION")
        lines.append(f'#include "{os.path.abspath(header)}"')
    lines += [
        "static void* allocate(sr_handle_t data, size_t size) { SR_UNUSED(data); return malloc(size); }",
        "static void deallocate(sr_handle_t data, void* p) { SR_UNUSED(data); free(p); }",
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
        f'    fprintf(ids, "#ifndef {prefix}_ASSETS_H_\\n#define {prefix}_ASSETS_H_\\n\\n");',
    ]
    for name in names:
        upper = name.upper()
        lines += [
            "    {",
            f"#ifdef {upper}_CLIP_NAMES",
            f"        static const char* const clip_names[] = {{ {upper}_CLIP_NAMES }};",
            f'        add_mesh("{name}", {name}_mesh(), clip_names, sizeof(clip_names) / sizeof(*clip_names));',
            "#else",
            f'        add_mesh("{name}", {name}_mesh(), NULL, 0);',
            "#endif",
            "    }",
        ]
    lines += [
        f'    fprintf(ids, "\\n#endif // {prefix}_ASSETS_H_\\n");',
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


def main():
    if len(sys.argv) < 5:
        sys.exit(__doc__)
    prefix, pack, ids = sys.argv[1], os.path.abspath(sys.argv[2]), os.path.abspath(sys.argv[3])
    headers = sys.argv[4:]
    os.makedirs(os.path.dirname(pack), exist_ok=True)
    with tempfile.TemporaryDirectory() as folder:
        source = os.path.join(folder, "make_pack.c")
        with open(source, "w") as f:
            f.write(program(prefix, pack, ids, headers))
        includes = [f"-I{os.path.join(REPO, path)}" for path in ("lib/backbuffer", "lib/sr_3d", "lib/sr_assets")]
        includes += sorted({f"-I{os.path.dirname(os.path.abspath(h))}" for h in headers})
        binary = os.path.join(folder, "make_pack")
        compiler = os.environ.get("CC", "cc")
        subprocess.run([compiler, "-std=gnu99", "-O1", "-DSR_PIXEL_RGB565_SWAPPED", "-w", *includes, "-o", binary, source, "-lm"], check=True)
        subprocess.run([binary], check=True)


if __name__ == "__main__":
    main()
