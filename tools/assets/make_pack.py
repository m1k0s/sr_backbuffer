#!/usr/bin/env python3
"""Makes an asset pack (lib/sr_assets) of generated headers of meshes, fonts, prefabs and scenes, with
the header of its ids.

    tools/assets/make_pack.py [--names] PREFIX PACK IDS HEADER...
    tools/assets/make_pack.py FOREST apps/forest/resources/forest.srpack \\
        apps/forest/forest_assets.h apps/content/meshes/character_male_g.h apps/forest/meshes/*.h
    tools/assets/make_pack.py RUIN_DASH apps/ruin_dash/resources/ruin_dash_fonts.srpack \\
        apps/ruin_dash/ruin_dash_fonts.h apps/content/fonts/minogram_6x10.h \\
        apps/content/fonts/noto_sans_mono_regular_13pt_7b.h apps/content/fonts/font8x8_basic.h
    tools/assets/make_pack.py RAID apps/scene_raid/resources/raid.srpack apps/scene_raid/raid_assets.h \\
        apps/scene_raid/prefabs/raid.h apps/content/meshes/character_male_g.h

Each HEADER is a mesh as MeshExporter.cs writes it, hand edits kept, <name>_mesh defined where
<NAME>_IMPLEMENTATION is; or several meshes, as tools/assets/m3g_to_header.py writes them, which
<NAME>_MESHES(X) lists, X(<mesh>) each, the pack naming each <mesh> after its <mesh>_mesh,
and with them the sprites <NAME>_SPRITES(X) lists, each <sprite> named after its <sprite>_sprite,
their sheets and images unnamed; or a font as tools/fonts/make_fonts.py writes it, declaring
extern const sr_font_t <name>. The pack names each mesh and font <name>, and each of a mesh's
clips <name>/<clip> (<NAME>_CLIP_NAMES), in the clips' order, so that the header's clip and bone
enums still index them; the clips of a header of several meshes, which have no names, are
<mesh>/0 and on. IDS gets a #define for each: <PREFIX>_MESH_<NAME>, <PREFIX>_CLIP_<NAME>_<CLIP>,
<PREFIX>_SPRITE_<NAME> and <PREFIX>_FONT_<NAME>, inside a guard named after IDS's file.

A HEADER can hold prefabs and scenes (sr_3d_scene.h) too, or alone, which it lists:

    #define RAID_PREFABS(X) X(gate) X(raider)       each a const sr_3d_prefab_t <prefab>_prefab
    #define RAID_SCENES(X) X(yard)                  each a const sr_3d_scene_t <scene>_scene
    #define RAID_NODE_NAMES "gate", "hand"          the names whose sr_assets_hash() its nodes' ids are
    #define GATE_PREFAB_CLIP_NAMES "shut", "open"   the gate's animations' clips, one animation after
                                                    another
    #define YARD_SCENE_CLIP_NAMES "idle", "run"     the same for a scene's environment

IDS then has <PREFIX>_PREFAB_<NAME> and <PREFIX>_SCENE_<NAME>, for sr_assets_get();
<PREFIX>_NODE_<NAME>, a node's id; and <PREFIX>_PREFAB_<NAME>_CLIP_<CLIP> and
<PREFIX>_SCENE_<NAME>_CLIP_<CLIP>, which unlike the others are indices, for sr_3d_world_node_play(),
from 0 in each animation. An animation without clips, which plays those of the mesh whose skin
it poses, gets that mesh's names, or if it has none, takes its turn in the list. A scene's
environment is listed as a prefab only if the game looks it up. What a prefab holds is packed, but has an id
only if a header given lists it: pass the header of a mesh that a prefab's header only includes. The
names and the ids of the nodes must match, and no name may stand for two values: it fails, saying
which, and writes nothing.

With --names before PREFIX, the pack holds the names of its ids too (sr_assets_name()), for a viewer:
its assets' names, its nodes' (<NAME>_NODE_NAMES), and those of the clips of each prefab's and scene's
animations, which become clips named <prefab>/<clip> or <scene>/<clip> (<clip> its index without
names) so that they have ids to name. The clips of a scene whose environment is also a listed prefab
are named once, for the prefab; those of an environment that scenes share, for the first scene.
Games don't need them, so packs are made without. IDS can be - to write no ids header, as for a pack
to look at in pack_viewer:

    tools/assets/make_pack.py --names RAID apps/pack_viewer/resources/raid.srpack - \\
        apps/scene_raid/prefabs/raid.h apps/content/meshes/character_male_g.h

It writes a C program that includes the headers and sr_assets.h with its writer, builds it with
the host's compiler (cc, or CC) in the boards' pixel format, SR_PIXEL_RGB565_SWAPPED, so that the
textures' pixels go in unchanged, and runs it. Run it again when a header changes; commit both outputs.

    tools/assets/make_pack.py --compare PACK HEADER...

checks a pack, such as one MeshExporter.cs's Export Asset Pack (Flattened) wrote, against the headers of
the same meshes and fonts: each, found by its name, must hold what its header does, a mesh's
submeshes' materials, their textures' pixels and its clips included, a sprite's sheet and its
image, a font's glyphs and image, a prefab's nodes, animations and what it holds, and a scene's
environment. It prints what differs.

    tools/assets/make_pack.py --view PACK PNG [IDS] [--time SECONDS]

draws a pack on a sheet, as a board's pixel format shows it: each mesh lit in a cell, its bounding
box filling it, tipped towards the camera and turned to show its -z side (a Unity export's front)
and its right; each sprite's first frame scaled to a cell; each named texture scaled to a cell;
each font's characters from space to '~'. Above them, each scene across the sheet, through its own
camera; and each prefab in a cell, as a mesh is, its own light lighting it if it has one. Both are as
they are instantiated, at the start of their first clips, or with --time once their animations
have played that many seconds. A scene without a camera is seen as a
prefab is.
Each is labelled with its name and id: names come from IDS, the ids header make_pack.py or
MeshExporter.cs wrote, found beside the pack or in the folder above if not given.

    tools/assets/make_pack.py --dump PACK [IDS]

prints what a pack holds, to answer whether something is in it: each scene's environment, camera,
clear and fog; each prefab's nodes as a tree, each with its kind, what it holds, its id, scope,
flags and placement, a light's or a camera's settings, then its animations and what they change;
each mesh, sprite, texture and font. An asset with no id, which only others point to, is #<index>
in its section; names come from IDS as for --view.

The programs build with the desktop builds' warnings as errors, so a header that an app would
fail to compile fails here too.
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def identifier(name):
    return re.sub(r"[^0-9A-Za-z]", "_", name)


def header_name(header):
    return identifier(os.path.splitext(os.path.basename(header))[0])


def is_font(header):
    """Whether a header is a font: make_fonts.py's declare extern const sr_font_t <name>."""
    with open(header) as f:
        return re.search(r"extern\s+const\s+sr_font_t\s+" + header_name(header) + r"\s*;", f.read()) is not None


def listed(header, kind):
    """The names that a header's <NAME>_<kind>(X) lists, for <kind> PREFABS or SCENES."""
    with open(header) as f:
        text = f.read().replace("\\\n", " ")
    macro = re.search(r"^[ \t]*#[ \t]*define[ \t]+" + header_name(header).upper() + "_" + kind + r"\(X\)(.*)$", text, re.M)
    return re.findall(r"\bX\(\s*(\w+)\s*\)", macro.group(1)) if macro else []


def is_one_mesh(header):
    """The preprocessor's condition that a header lists nothing, so is a mesh named after it."""
    upper = header_name(header).upper()
    return " && ".join(f"!defined({upper}_{kind})" for kind in ("MESHES", "SPRITES", "PREFABS", "SCENES"))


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


MAKE = r"""
#define MAXIMUM 16384
static sr_assets_entry_t entries[MAXIMUM];
static uint32_t count;
static FILE* ids;
static bool failed;

// What IDS defines, to find a name that would stand for two values.
static struct { char* name; uint32_t value; } defined[MAXIMUM];
static uint32_t defined_count;

static void add(sr_assets_type_t type, const char* name, const void* asset)
{
    if (count == MAXIMUM) { fprintf(stderr, "make_pack: too many assets\n"); exit(1); }
    entries[count++] = (sr_assets_entry_t){ type, name, asset };
}
// a, between and b, in memory that is never freed.
static char* join(const char* a, const char* between, const char* b)
{
    const size_t length = strlen(a) + strlen(between) + strlen(b) + 1;
    char* joined = (char*)malloc(length);
    if (joined == NULL) { exit(1); }
    snprintf(joined, length, "%s%s%s", a, between, b);
    return joined;
}
// A #define of PREFIX_kind_name, in upper case, for a value, once however many times it is asked for.
static void define_value(const char* kind, const char* name, const char* format, uint32_t value)
{
    char* macro = join(join(PREFIX "_", kind, "_"), "", name);
    for (char* c = macro + strlen(PREFIX); *c != 0; ++c)
    {
        if (*c >= 'a' && *c <= 'z') { *c = (char)(*c - 'a' + 'A'); }
        else if (!((*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9'))) { *c = '_'; }
    }
    for (uint32_t i = 0; i < defined_count; ++i)
    {
        if (strcmp(defined[i].name, macro) != 0) { continue; }
        if (defined[i].value != value) { fprintf(stderr, "make_pack: %s would stand for two things\n", macro); failed = true; }
        free(macro);
        return;
    }
    if (defined_count == MAXIMUM) { fprintf(stderr, "make_pack: too many ids\n"); exit(1); }
    defined[defined_count].name = macro;
    defined[defined_count++].value = value;
    char text[16];
    snprintf(text, sizeof(text), format, (unsigned)value);
    fprintf(ids, "#define %s %s\n", macro, text);
}
static void define(const char* kind, const char* name) { define_value(kind, name, "0x%08xu", sr_assets_hash(name)); }

// The meshes whose clips have names, for the prefabs whose animations play them.
static struct { const sr_3d_mesh_t* mesh; const char* const* names; uint32_t count; } named_clips[MAXIMUM];
static uint32_t named_clips_count;

static void add_mesh(const char* name, const sr_3d_mesh_t* mesh, const char* const* clip_names, uint32_t clips_count)
{
    add(SR_ASSETS_TYPE_MESH, name, mesh);
    define("MESH", name);
    if (clip_names != NULL)
    {
        named_clips[named_clips_count].mesh = mesh;
        named_clips[named_clips_count].names = clip_names;
        named_clips[named_clips_count++].count = clips_count;
    }
    // Clips without names are named by their index.
    for (uint32_t i = 0; i < (clip_names != NULL ? clips_count : mesh->clips_count) && i < mesh->clips_count; ++i)
    {
        char index[12];
        snprintf(index, sizeof(index), "%u", (unsigned)i);
        const char* clip = join(name, "/", clip_names != NULL ? clip_names[i] : index);
        add(SR_ASSETS_TYPE_CLIP, clip, &mesh->clips[i]);
        define("CLIP", clip);
    }
}
// Adds a prefab's or a scene's own clip, with a name, so that the pack can name it: only with NAMES.
// It is <name>/<clip>, or <name>/2/<clip> and so on where another clip has that name, as
// MeshExporter.cs names them.
static void add_own_clip(const char* name, const sr_3d_animation_clip_t* clip, const char* const* clip_names, uint32_t clips_count, uint32_t index)
{
    if (!NAMES) { return; }
    char number[12];
    snprintf(number, sizeof(number), "%u", (unsigned)index);
    const char* clip_name = index < clips_count ? clip_names[index] : number;
    const char* full = join(name, "/", clip_name);
    uint32_t others = 1;
    for (uint32_t i = 0; i < count; ++i)
    {
        if (entries[i].type != SR_ASSETS_TYPE_CLIP || strcmp(entries[i].name, full) != 0) { continue; }
        char between[16];
        snprintf(between, sizeof(between), "/%u/", (unsigned)++others);
        full = join(name, between, clip_name);
        i = UINT32_MAX; // From the first entry again.
    }
    add(SR_ASSETS_TYPE_CLIP, full, clip);
}
// The prefabs whose nodes' ids are checked: those listed and the scenes' environments.
static const sr_3d_prefab_t* prefabs[MAXIMUM];
static uint32_t prefabs_count;
// Adds a prefab to them: false if it is there already, as one both listed and a scene's environment.
static bool add_checked_prefab(const sr_3d_prefab_t* prefab)
{
    for (uint32_t i = 0; i < prefabs_count; ++i) { if (prefabs[i] == prefab) { return false; } }
    prefabs[prefabs_count++] = prefab;
    return true;
}
// Defines the clips' indices of a prefab's animations, or a scene's environment's: kind_name_CLIP_clip,
// from clip_names, which name each animation's clips in turn. One without clips of its own takes the
// names of the mesh whose skin it poses, or if that mesh has none, the next of clip_names, as many
// as its clips. With add_clips, its own clips are added too (add_own_clip()): once a prefab, as the
// pack holds them once, and a section can't have more ids than records.
static void define_clips(const char* kind, const char* name, const sr_3d_prefab_t* prefab, const char* const* clip_names, uint32_t clips_count, bool add_clips)
{
    const char* clip = join(name, "_", "CLIP");
    uint32_t clips = 0;
    for (uint32_t i = 0; i < prefab->animations_count; ++i)
    {
        const sr_3d_prefab_animation_t* animation = &prefab->animations[i];
        uint32_t own = animation->clips_count;
        if (animation->channels_count == 0 && animation->clips_count == 0)
        {
            // The clips of the first mesh whose skin it poses.
            const sr_3d_mesh_t* mesh = NULL;
            for (uint32_t j = 0; j < prefab->nodes_count && mesh == NULL; ++j)
            {
                const sr_3d_node_t* node = &prefab->nodes[j];
                if ((node->flags & SR_3D_NODE_SKIN_POSED_BY_ANIMATION) != 0 && node->animation == i && node->kind == SR_3D_NODE_KIND_MESH && node->object < prefab->meshes_count)
                {
                    mesh = prefab->meshes[node->object];
                }
            }
            bool named = false;
            for (uint32_t j = 0; j < named_clips_count; ++j)
            {
                if (named_clips[j].mesh != mesh) { continue; }
                named = true;
                for (uint32_t k = 0; k < named_clips[j].count; ++k) { define_value(kind, join(clip, "_", named_clips[j].names[k]), "%u", k); }
            }
            own = named || mesh == NULL ? 0 : mesh->clips_count;
        }
        for (uint32_t j = 0; j < own; ++j, ++clips)
        {
            if (clips < clips_count) { define_value(kind, join(clip, "_", clip_names[clips]), "%u", j); }
            if (add_clips && j < animation->clips_count) { add_own_clip(name, &animation->clips[j], clip_names, clips_count, clips); }
        }
    }
    if (clip_names != NULL && clips != clips_count)
    {
        fprintf(stderr, "make_pack: %s has %u clips to name, but names for %u\n", name, (unsigned)clips, (unsigned)clips_count);
        failed = true;
    }
}
static void add_prefab(const char* name, const sr_3d_prefab_t* prefab, const char* const* clip_names, uint32_t clips_count)
{
    add(SR_ASSETS_TYPE_PREFAB, name, prefab);
    define("PREFAB", name);
    define_clips("PREFAB", name, prefab, clip_names, clips_count, add_checked_prefab(prefab));
}
static void add_scene(const char* name, const sr_3d_scene_t* scene, const char* const* clip_names, uint32_t clips_count)
{
    add(SR_ASSETS_TYPE_SCENE, name, scene);
    define("SCENE", name);
    if (scene->environment != NULL)
    {
        define_clips("SCENE", name, scene->environment, clip_names, clips_count, add_checked_prefab(scene->environment));
    }
}
// The nodes' names, which the pack names with NAMES.
static const char* const* node_names;
static uint32_t node_names_count;
// Defines the nodes' names, each of which must be some node's, as each node's id must be a name's.
static void add_node_names(const char* const* names, uint32_t names_count)
{
    node_names = names;
    node_names_count = names_count;
    for (uint32_t i = 0; i < names_count; ++i)
    {
        bool found = false;
        for (uint32_t j = 0; j < prefabs_count && !found; ++j)
        {
            for (uint32_t k = 0; k < prefabs[j]->nodes_count && !found; ++k) { found = prefabs[j]->nodes[k].id == sr_assets_hash(names[i]); }
        }
        if (!found) { fprintf(stderr, "make_pack: no node has the id of \"%s\", 0x%08x\n", names[i], (unsigned)sr_assets_hash(names[i])); failed = true; }
        define("NODE", names[i]);
    }
    for (uint32_t j = 0; j < prefabs_count; ++j)
    {
        for (uint32_t k = 0; k < prefabs[j]->nodes_count; ++k)
        {
            bool found = prefabs[j]->nodes[k].id == 0;
            for (uint32_t i = 0; i < names_count && !found; ++i) { found = prefabs[j]->nodes[k].id == sr_assets_hash(names[i]); }
            if (!found) { fprintf(stderr, "make_pack: node %u's id, 0x%08x, is no listed name's\n", (unsigned)k, (unsigned)prefabs[j]->nodes[k].id); failed = true; }
        }
    }
}
// Writes the pack, once it loads.
static int write_pack(const char* path)
{
    if (failed) { return 1; }
    const sr_allocator_t allocator = { .allocate = allocate, .free = deallocate };
    void* pack;
    uint32_t size;
    const sr_assets_write_args_t args = { .names = NAMES, .extra_names = node_names, .extra_names_count = node_names_count };
    if (!sr_assets_write_with_args(entries, count, allocator, &pack, &size, args))
    {
        fprintf(stderr, "make_pack: two assets have the same id%s\n", NAMES ? ", or two names the same hash" : "");
        return 1;
    }
    sr_assets_t* assets = sr_assets_load(pack, size, allocator);
    if (assets == NULL) { fprintf(stderr, "make_pack: the pack doesn't load: an asset breaks what its struct asks\n"); return 1; }
    sr_assets_unload(assets);
    FILE* out = fopen(path, "wb");
    if (out == NULL || fwrite(pack, 1, size, out) != size || fclose(out) != 0) { return 1; }
    printf("%u assets, %u bytes\n", (unsigned)count, (unsigned)size);
    return 0;
}
"""


def program(prefix, pack, ids, headers, names=False):
    """The program that writes the pack and the ids header to the two paths it is given."""
    guard = header_name(ids).upper() + "_H_"
    lines = prelude(headers) + [f'#define PREFIX "{prefix}"', f"#define NAMES {'true' if names else 'false'}", MAKE]
    lines += [
        "int main(int argc, char** argv)",
        "{",
        "    if (argc != 3) { return 1; }",
        '    ids = fopen(argv[2], "w");',
        "    if (ids == NULL) { return 1; }",
        '    fprintf(ids, "// The ids of the assets in %s, for sr_assets_get(), as tools/assets/make_pack.py\\n", "' + os.path.basename(pack) + '");',
        '    fprintf(ids, "// writes them: sr_assets_hash() of each asset\'s name.\\n");',
    ]
    if any(listed(header, "PREFABS") or listed(header, "SCENES") for header in headers):
        lines += [
            '    fprintf(ids, "// %s_NODE_<NAME> is a node\'s id, and %s_PREFAB_<NAME>_CLIP_<CLIP> and %s_SCENE_<NAME>_CLIP_<CLIP>\\n", PREFIX, PREFIX, PREFIX);',
            '    fprintf(ids, "// a clip\'s index, for sr_3d_world_node_play().\\n");',
        ]
    lines.append(f'    fprintf(ids, "\\n#ifndef {guard}\\n#define {guard}\\n\\n");')
    for header in headers:
        name = header_name(header)
        upper = name.upper()
        if is_font(header):
            lines += [
                f'    add(SR_ASSETS_TYPE_FONT, "{name}", &{name});',
                f'    define("FONT", "{name}");',
            ]
            continue
        lines += [
            f"#if defined({upper}_MESHES)",
            "#define MAKE_PACK_MESH(mesh) add_mesh(#mesh, &mesh##_mesh, NULL, 0);",
            f"    {upper}_MESHES(MAKE_PACK_MESH)",
            "#undef MAKE_PACK_MESH",
            "#endif",
            f"#if defined({upper}_SPRITES)",
            "#define MAKE_PACK_SPRITE(sprite) add(SR_ASSETS_TYPE_SPRITE, #sprite, &sprite##_sprite); define(\"SPRITE\", #sprite);",
            f"    {upper}_SPRITES(MAKE_PACK_SPRITE)",
            "#undef MAKE_PACK_SPRITE",
            "#endif",
            f"#if {is_one_mesh(header)}",
            *add_with_clips("mesh", name, f"{upper}_CLIP_NAMES"),
            "#endif",
        ]
    # The prefabs once every mesh's clips have their names, the scenes once every prefab has named its
    # clips, then the nodes' names once every node is known.
    for header in headers:
        for prefab in listed(header, "PREFABS"):
            lines += add_with_clips("prefab", prefab, f"{prefab.upper()}_PREFAB_CLIP_NAMES")
    for header in headers:
        for scene in listed(header, "SCENES"):
            lines += add_with_clips("scene", scene, f"{scene.upper()}_SCENE_CLIP_NAMES")
    lines.append("    static const char* const node_names[] = {")
    for header in headers:
        macro = f"{header_name(header).upper()}_NODE_NAMES"
        lines += [f"#if defined({macro})", f"        {macro},", "#endif"]
    lines += [
        "        NULL",
        "    };",
        "    add_node_names(node_names, sizeof(node_names) / sizeof(*node_names) - 1);",
        f'    fprintf(ids, "\\n#endif // {guard}\\n");',
        "    if (fclose(ids) != 0) { return 1; }",
        "    return write_pack(argv[1]);",
        "}",
    ]
    return "\n".join(lines) + "\n"


def add_with_clips(kind, name, macro):
    """The lines that add a mesh, a prefab or a scene, with its clips' names if its header has their macro."""
    return [
        f"#if defined({macro})",
        "    {",
        f"        static const char* const clip_names[] = {{ {macro} }};",
        f'        add_{kind}("{name}", &{name}_{kind}, clip_names, sizeof(clip_names) / sizeof(*clip_names));',
        "    }",
        "#else",
        f'    add_{kind}("{name}", &{name}_{kind}, NULL, 0);',
        "#endif",
    ]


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
static void compare_clips(const char* name, const sr_3d_animation_clip_t* a, uint32_t a_count, const sr_3d_animation_clip_t* b, uint32_t b_count)
{
    if (a_count != b_count) { differ(name, "clips_count"); return; }
    for (uint32_t i = 0; i < a_count; ++i)
    {
        const sr_3d_animation_clip_t* c = &a[i];
        const sr_3d_animation_clip_t* d = &b[i];
        if (c->frames_per_second != d->frames_per_second || c->first_frame != d->first_frame || c->frames_count != d->frames_count ||
            c->loops != d->loops || !same(c->frame_times, d->frame_times, ((size_t)c->frames_count + (c->loops ? 1u : 0u)) * 4u))
        {
            differ(name, "a clip");
        }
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
    compare_clips(name, a->clips, a->clips_count, b->clips, b->clips_count);
}
static void compare_sprite(const char* name, const sr_3d_sprite_t* sprite, const sr_3d_sprite_t* packed)
{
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
// Their arrays hold structs without padding, which a pack holds as they are.
static void compare_prefab(const char* name, const sr_3d_prefab_t* a, const sr_3d_prefab_t* b)
{
    if (a->nodes_count != b->nodes_count || !same(a->nodes, b->nodes, a->nodes_count * sizeof(sr_3d_node_t))) { differ(name, "the nodes"); }
    if (a->cameras_count != b->cameras_count || !same(a->cameras, b->cameras, a->cameras_count * sizeof(sr_3d_node_camera_t))) { differ(name, "the cameras"); }
    if (a->lights_count != b->lights_count || !same(a->lights, b->lights, a->lights_count * sizeof(sr_3d_node_light_t))) { differ(name, "the lights"); }
    if (a->meshes_count != b->meshes_count || a->sprites_count != b->sprites_count) { differ(name, "what the nodes hold"); return; }
    for (uint32_t i = 0; i < a->meshes_count; ++i) { compare(name, a->meshes[i], b->meshes[i]); }
    for (uint32_t i = 0; i < a->sprites_count; ++i) { compare_sprite(name, a->sprites[i], b->sprites[i]); }
    if (a->animations_count != b->animations_count) { differ(name, "animations_count"); return; }
    for (uint32_t i = 0; i < a->animations_count; ++i)
    {
        const sr_3d_prefab_animation_t* c = &a->animations[i];
        const sr_3d_prefab_animation_t* d = &b->animations[i];
        if (c->node != d->node || c->channels_count != d->channels_count || c->values_count != d->values_count || c->frames_count != d->frames_count ||
            !same(c->channels, d->channels, c->channels_count * sizeof(sr_3d_node_channel_t)) ||
            !same(c->frames, d->frames, (size_t)c->frames_count * c->values_count * sizeof(int32_t)))
        {
            differ(name, "an animation");
        }
        compare_clips(name, c->clips, c->clips_count, d->clips, d->clips_count);
    }
}
static void compare_scene(const char* name, const sr_3d_scene_t* a, const sr_3d_scene_t* b)
{
    if ((a->environment == NULL) != (b->environment == NULL)) { differ(name, "the environment"); }
    else if (a->environment != NULL) { compare_prefab(name, a->environment, b->environment); }
    compare_texture(name, a->background_image, b->background_image);
    if ((a->fog == NULL) != (b->fog == NULL) || (a->fog != NULL && (memcmp(a->fog->color, b->fog->color, 3) != 0 ||
        a->fog->near_distance != b->fog->near_distance || a->fog->far_distance != b->fog->far_distance)))
    {
        differ(name, "the fog");
    }
    if (a->camera != b->camera || a->clear != b->clear || memcmp(a->background_color, b->background_color, 3) != 0) { differ(name, "the camera or the clear"); }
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

    def compare_named(type_name, struct, function, name, asset):
        return (f'    {{ const {struct}* packed = (const {struct}*)sr_assets_get(assets, SR_ASSETS_TYPE_{type_name}, sr_assets_hash({name})); '
                f'if (packed == NULL) {{ differ({name}, "presence"); }} else {{ {function}({name}, {asset}, packed); }} }}')

    for header in headers:
        name = header_name(header)
        upper = name.upper()
        if is_font(header):
            source += compare_named("FONT", "sr_font_t", "compare_font", f'"{name}"', f"&{name}") + "\n"
            continue
        source += f"#if defined({upper}_MESHES)\n"
        source += "#define MAKE_PACK_MESH(mesh) " + compare_named("MESH", "sr_3d_mesh_t", "compare", "#mesh", "&mesh##_mesh") + "\n"
        source += f"    {upper}_MESHES(MAKE_PACK_MESH)\n"
        source += "#undef MAKE_PACK_MESH\n#endif\n"
        source += f"#if defined({upper}_SPRITES)\n"
        source += "#define MAKE_PACK_SPRITE(sprite) " + compare_named("SPRITE", "sr_3d_sprite_t", "compare_sprite", "#sprite", "&sprite##_sprite") + "\n"
        source += f"    {upper}_SPRITES(MAKE_PACK_SPRITE)\n"
        source += "#undef MAKE_PACK_SPRITE\n#endif\n"
        source += f"#if {is_one_mesh(header)}\n"
        source += compare_named("MESH", "sr_3d_mesh_t", "compare", f'"{name}"', f"&{name}_mesh") + "\n#endif\n"
        for prefab in listed(header, "PREFABS"):
            source += compare_named("PREFAB", "sr_3d_prefab_t", "compare_prefab", f'"{prefab}"', f"&{prefab}_prefab") + "\n"
        for scene in listed(header, "SCENES"):
            source += compare_named("SCENE", "sr_3d_scene_t", "compare_scene", f'"{scene}"', f"&{scene}_scene") + "\n"
    source += '    printf(differences == 0 ? "the pack matches the headers\\n" : "%u differences\\n", (unsigned)differences);\n'
    source += "    sr_assets_unload(assets);\n    return differences != 0;\n}\n"
    return source


LOAD = r"""
// The pack at a path, loaded, and its size; or the program exits, saying why.
static sr_assets_t* load_pack(const char* path, sr_allocator_t allocator, long* size)
{
    FILE* in = fopen(path, "rb");
    if (in == NULL) { fprintf(stderr, "make_pack: no pack\n"); exit(1); }
    fseek(in, 0, SEEK_END);
    *size = ftell(in);
    fseek(in, 0, SEEK_SET);
    uint8_t* data = (uint8_t*)malloc((size_t)*size);
    if (data == NULL || fread(data, 1, (size_t)*size, in) != (size_t)*size) { exit(1); }
    fclose(in);
    sr_assets_t* assets = sr_assets_load(data, (uint32_t)*size, allocator);
    if (assets == NULL) { fprintf(stderr, "make_pack: the pack doesn't load\n"); exit(1); }
    return assets;
}
"""

VIEW = r"""
#define SR_3D_SCENE_IMPLEMENTATION
#include "sr_3d_scene.h"
#include "noto_sans_regular_8pt_7b.h"
#define CELL 192
#define COLUMNS 5
#define MARGIN 8
static const sr_pixel_t background = sr_pack_pixel(40, 44, 52);
static const sr_pixel_t panel = sr_pack_pixel(28, 31, 38);
static const sr_pixel_t ink = sr_pack_pixel(200, 204, 212);
static const sr_pixel_t faint = sr_pack_pixel(130, 136, 148);
static const sr_font_t* const label_font = &noto_sans_regular_8pt_7b;
static int32_t label;     // The height under a cell for its three lines of label.

static void view_text(sr_backbuffer_t* sheet, const sr_font_t* font, const char* text, int32_t x, int32_t top, sr_pixel_t color)
{
    sr_draw_text(sheet, SR_CLIP_CHECKED_NONE, (uint32_t)strlen(text), text, (int16_t)x, (int16_t)(top + font->baseline), 0, 0, font, color);
}
// An asset's name in the ids header, or "?".
static const char* view_name(sr_assets_type_t type, uint32_t hash)
{
    for (uint32_t i = 0; i < sizeof(names) / sizeof(*names); ++i)
    {
        if (names[i].type == type && names[i].hash == hash) { return names[i].name; }
    }
    return "?";
}
// A cell's label: its name, its id and what it holds.
static void view_label(sr_backbuffer_t* sheet, int32_t x, int32_t y, sr_assets_type_t type, uint32_t hash, const char* more, const char* holds)
{
    char id[48];
    snprintf(id, sizeof(id), "0x%08x%s", (unsigned)hash, more);
    view_text(sheet, label_font, view_name(type, hash), x, y, ink);
    view_text(sheet, label_font, id, x, y + label_font->y_advance, faint);
    view_text(sheet, label_font, holds, x, y + label_font->y_advance * 2, faint);
}
// The named assets of a type: those in the ids header first, in its order, then the others.
static uint32_t view_list(const sr_assets_t* assets, sr_assets_type_t type, uint32_t* hashes)
{
    uint32_t count = 0;
    for (uint32_t i = 0; i < sizeof(names) / sizeof(*names); ++i)
    {
        if (names[i].type == type && sr_assets_get(assets, type, names[i].hash) != NULL) { hashes[count++] = names[i].hash; }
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
// The light on what has none of its own, over the camera's left shoulder as view_camera() places it.
static const sr_3d_color_t white = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 };
static const sr_3d_quaternion_t light_rotation = { (int32_t)(-0.660511 * SR_3D_QUATERNION_ONE), (int32_t)(0.525312 * SR_3D_QUATERNION_ONE), 0, (int32_t)(0.536445 * SR_3D_QUATERNION_ONE) };

// A camera that a box fills the view of, turned to see its front and its right from above.
static void view_camera(sr_3d_camera_t* camera, const sr_backbuffer_t* cell, const sr_fixed_t* center, const sr_fixed_t* extents)
{
    // The box's half-diagonal, worked out relative to its largest half-size so that the squares
    // stay under 3.
    sr_fixed_t largest = SR_FIXED_1 / 64;
    for (uint32_t i = 0; i < 3; ++i) { largest = extents[i] > largest ? extents[i] : largest; }
    sr_fixed_t squares = 0;
    for (uint32_t i = 0; i < 3; ++i)
    {
        const sr_fixed_t ratio = SR_FIXED_DIV(extents[i], largest);
        squares += SR_FIXED_MUL(ratio, ratio);
    }
    // A box of no size, such as an unscaled sprite's, is seen as one of the smallest.
    if (squares < SR_FIXED_1) { squares = SR_FIXED_1; }
    const sr_fixed_t radius = SR_FIXED_MUL(largest, SR_FIXED_MUL(squares, sr_maths_reciprocal_sqrt(squares)));
    camera->half_width = SR_INT32_TO_FIXED(cell->width) / 2;
    camera->half_height = SR_INT32_TO_FIXED(cell->height) / 2;
    // 40 degrees fits a sphere of the radius at 2.92 times it.
    const sr_fixed_t distance = radius * 3;
    sr_3d_perspective_init(&camera->projection, SR_INT32_TO_FIXED(40), SR_FIXED_DIV(camera->half_width, camera->half_height), distance - radius - radius / 8, distance + radius + radius / 8);
    sr_fixed_t tilt_sin, tilt_cos, turn_sin, turn_cos;
    sr_maths_trig(SR_INT32_TO_FIXED(340), &tilt_sin, &tilt_cos);
    sr_maths_trig(SR_INT32_TO_FIXED(145), &turn_sin, &turn_cos);
    sr_3d_transform_identity(&camera->transform);
    sr_3d_transform_translate(&camera->transform, center[0], center[1], center[2]);
    sr_3d_transform_rotate_y(&camera->transform, turn_sin, turn_cos);
    sr_3d_transform_rotate_x(&camera->transform, tilt_sin, tilt_cos);
    sr_3d_transform_translate(&camera->transform, 0, 0, distance);
}
// A mesh in a cell, its bounding box filling the view.
static void view_mesh(sr_backbuffer_t* cell, sr_3d_z_buffer_t* z_buffer, const sr_3d_mesh_t* packed)
{
    sr_3d_mesh_t mesh = *packed;
    if (mesh.positions_extents[0] == 0 && mesh.positions_extents[1] == 0 && mesh.positions_extents[2] == 0) { sr_3d_mesh_compute_extents(&mesh); }
    sr_3d_camera_t camera;
    view_camera(&camera, cell, mesh.positions_center, mesh.positions_extents);
    sr_3d_light_t light;
    light.color = white;
    sr_3d_transform_identity(&light.transform);
    sr_3d_transform_rotate(&light.transform, &light_rotation);
    sr_3d_transform_t model;
    sr_3d_transform_identity(&model);
    sr_3d_clear(cell, z_buffer, panel);
    sr_3d_draw_mesh(cell, z_buffer, &camera, &light, &mesh, NULL, &model);
}
// The box round a world's visible meshes and sprites. A sprite's is as large as any way it faces.
static void view_world_box(const sr_3d_world_t* world, sr_fixed_t* center, sr_fixed_t* extents)
{
    sr_fixed_t low[3] = { SR_FIXED_MAX, SR_FIXED_MAX, SR_FIXED_MAX };
    sr_fixed_t high[3] = { -SR_FIXED_MAX, -SR_FIXED_MAX, -SR_FIXED_MAX };
    bool hidden = false;
    for (sr_3d_world_node_handle_t n = world->root; n != SR_3D_WORLD_NODE_NONE; n = sr_3d_world_node_next(world, world->root, n, hidden))
    {
        const sr_3d_world_node_t* node = sr_3d_world_node(world, n);
        hidden = !node->visible;
        if (hidden || (node->kind != SR_3D_NODE_KIND_MESH && node->kind != SR_3D_NODE_KIND_SPRITE)) { continue; }
        sr_fixed_t middle[3] = { 0, 0, 0 };
        sr_fixed_t half[3];
        if (node->kind == SR_3D_NODE_KIND_MESH)
        {
            sr_3d_mesh_t mesh = *(const sr_3d_mesh_t*)node->object;
            if (mesh.positions_extents[0] == 0 && mesh.positions_extents[1] == 0 && mesh.positions_extents[2] == 0) { sr_3d_mesh_compute_extents(&mesh); }
            memcpy(middle, mesh.positions_center, sizeof(middle));
            memcpy(half, mesh.positions_extents, sizeof(half));
        }
        else
        {
            const sr_fixed_t* size = ((const sr_3d_sprite_t*)node->object)->size;
            half[0] = half[1] = half[2] = size[0] > size[1] ? size[0] : size[1];
        }
        sr_3d_transform_t transform;
        sr_3d_world_node_transform(world, n, &transform);
        for (uint32_t corner = 0; corner < 8; ++corner)
        {
            sr_fixed_t point[3], placed[3];
            for (uint32_t i = 0; i < 3; ++i) { point[i] = middle[i] + ((corner >> i & 1u) != 0 ? half[i] : -half[i]); }
            sr_3d_transform_point(placed, &transform, point);
            for (uint32_t i = 0; i < 3; ++i)
            {
                low[i] = placed[i] < low[i] ? placed[i] : low[i];
                high[i] = placed[i] > high[i] ? placed[i] : high[i];
            }
        }
    }
    for (uint32_t i = 0; i < 3; ++i)
    {
        const bool empty = low[i] > high[i];
        center[i] = empty ? 0 : low[i] / 2 + high[i] / 2;
        extents[i] = empty ? 0 : high[i] / 2 - low[i] / 2;
    }
}
// How far worlds' animations are played before they are drawn: --time.
static sr_fixed_t view_seconds;
// A world just made, its animations played for view_seconds, through its camera, or one that it
// fills the view of.
static void view_world(sr_backbuffer_t* cell, sr_3d_z_buffer_t* z_buffer, sr_3d_world_t* world)
{
    sr_3d_world_advance(world, view_seconds);
    sr_3d_camera_t camera;
    if (world->camera == SR_3D_WORLD_NODE_NONE)
    {
        sr_fixed_t center[3], extents[3];
        view_world_box(world, center, extents);
        view_camera(&camera, cell, center, extents);
    }
    sr_3d_clear(cell, z_buffer, panel);
    sr_3d_world_draw(world, cell, z_buffer, .camera = world->camera == SR_3D_WORLD_NODE_NONE ? &camera : NULL);
}
static bool view_scene(sr_backbuffer_t* cell, sr_3d_z_buffer_t* z_buffer, const sr_3d_scene_t* scene, sr_allocator_t allocator)
{
    sr_3d_world_t* world = sr_3d_world_create(scene, allocator);
    if (world == NULL) { return false; }
    view_world(cell, z_buffer, world);
    sr_3d_world_destroy(world);
    return true;
}
// A prefab, with a light for when it has none: a world uses the first.
static bool view_prefab(sr_backbuffer_t* cell, sr_3d_z_buffer_t* z_buffer, const sr_3d_prefab_t* prefab, sr_allocator_t allocator)
{
    static const sr_3d_node_light_t light = { .color = { SR_FIXED_1, SR_FIXED_1, SR_FIXED_1 }, .type = SR_3D_NODE_LIGHT_DIRECTIONAL };
    const sr_3d_scene_t scene = { .environment = prefab };
    sr_3d_world_t* world = sr_3d_world_create(&scene, allocator);
    if (world == NULL) { return false; }
    const sr_3d_world_node_handle_t node = sr_3d_world_node_add(world, SR_3D_NODE_KIND_LIGHT, &light, world->root);
    if (node == SR_3D_WORLD_NODE_NONE) { return false; }
    sr_3d_world_node(world, node)->placement.rotation = light_rotation;
    view_world(cell, z_buffer, world);
    sr_3d_world_destroy(world);
    return true;
}
// Part of the sheet as a pixmap of its own.
static sr_backbuffer_t* view_cell(const sr_backbuffer_t* sheet, int32_t x, int32_t y, int32_t width, int32_t height, sr_allocator_t allocator)
{
    sr_backbuffer_t* cell = sr_pixmap_create((uint16_t)width, (uint16_t)height, sheet->buffer + y * sheet->pitch + x * (int32_t)sizeof(sr_pixel_t), allocator, allocator);
    if (cell == NULL) { exit(1); }
    cell->pitch = sheet->pitch;
    return cell;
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
    if (argc != 3 && argc != 4) { return 1; }
    view_seconds = argc == 4 ? (sr_fixed_t)strtol(argv[3], NULL, 10) : 0;
    const sr_allocator_t allocator = { .allocate = allocate, .free = deallocate };
    long size;
    sr_assets_t* assets = load_pack(argv[1], allocator, &size);
    label = label_font->y_advance * 3 + 2;

    uint32_t* meshes = (uint32_t*)malloc(sizeof(uint32_t) * (assets->sections[SR_ASSETS_TYPE_MESH].ids_count + 1u));
    uint32_t* sprites = (uint32_t*)malloc(sizeof(uint32_t) * (assets->sections[SR_ASSETS_TYPE_SPRITE].ids_count + 1u));
    uint32_t* textures = (uint32_t*)malloc(sizeof(uint32_t) * (assets->sections[SR_ASSETS_TYPE_TEXTURE].ids_count + 1u));
    uint32_t* fonts = (uint32_t*)malloc(sizeof(uint32_t) * (assets->sections[SR_ASSETS_TYPE_FONT].ids_count + 1u));
    uint32_t* scenes = (uint32_t*)malloc(sizeof(uint32_t) * (assets->sections[SR_ASSETS_TYPE_SCENE].ids_count + 1u));
    uint32_t* prefabs = (uint32_t*)malloc(sizeof(uint32_t) * (assets->sections[SR_ASSETS_TYPE_PREFAB].ids_count + 1u));
    const uint32_t scenes_count = view_list(assets, SR_ASSETS_TYPE_SCENE, scenes);
    const uint32_t prefabs_count = view_list(assets, SR_ASSETS_TYPE_PREFAB, prefabs);
    const uint32_t meshes_count = view_list(assets, SR_ASSETS_TYPE_MESH, meshes);
    const uint32_t sprites_count = view_list(assets, SR_ASSETS_TYPE_SPRITE, sprites);
    const uint32_t textures_count = view_list(assets, SR_ASSETS_TYPE_TEXTURE, textures);
    const uint32_t fonts_count = view_list(assets, SR_ASSETS_TYPE_FONT, fonts);

    // A heading, the scenes across the sheet, the prefabs', meshes', sprites' and textures' cells, then a row for each font, tall enough for its
    // characters wrapped to the sheet's width.
    const int32_t width = MARGIN + COLUMNS * (CELL + MARGIN);
    const int32_t heading = MARGIN + label_font->y_advance * 2;
    const int32_t scene_width = width - 2 * MARGIN;
    const int32_t scene_height = scene_width * 2 / 3;
    int32_t height = heading + (int32_t)scenes_count * (scene_height + label + MARGIN);
    height += (int32_t)(view_rows(prefabs_count) + view_rows(meshes_count) + view_rows(sprites_count) + view_rows(textures_count)) * (CELL + label + MARGIN);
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
    sr_3d_z_buffer_t* scene_z_buffer = sr_3d_z_buffer_create((uint16_t)scene_width, (uint16_t)scene_height, allocator);
    if (pixels == NULL || sheet == NULL || z_buffer == NULL || scene_z_buffer == NULL) { return 1; }
    sr_clear(sheet, background);

    char line[256];
    const char* slash = strrchr(argv[1], '/');
    snprintf(line, sizeof(line), "%s: %u bytes, %u scenes, %u prefabs, %u meshes, %u sprites, %u textures, %u fonts", slash != NULL ? slash + 1 : argv[1], (unsigned)size,
             (unsigned)scenes_count, (unsigned)prefabs_count, (unsigned)meshes_count, (unsigned)sprites_count, (unsigned)textures_count, (unsigned)fonts_count);
    view_text(sheet, label_font, line, MARGIN, MARGIN / 2, ink);

    int32_t top = heading;
    for (uint32_t i = 0; i < scenes_count; ++i)
    {
        const sr_3d_scene_t* scene = (const sr_3d_scene_t*)sr_assets_get(assets, SR_ASSETS_TYPE_SCENE, scenes[i]);
        sr_backbuffer_t* cell = view_cell(sheet, MARGIN, top, scene_width, scene_height, allocator);
        if (!view_scene(cell, scene_z_buffer, scene, allocator)) { return 1; }
        sr_backbuffer_destroy(cell);
        snprintf(line, sizeof(line), "%u nodes%s%s%s", scene->environment != NULL ? (unsigned)scene->environment->nodes_count : 0u, scene->camera == 0 ? ", no camera" : "",
                 scene->fog != NULL ? ", fog" : "", scene->background_image != NULL ? ", background image" : "");
        view_label(sheet, MARGIN, top + scene_height + 1, SR_ASSETS_TYPE_SCENE, scenes[i], "", line);
        top += scene_height + label + MARGIN;
    }

    for (uint32_t i = 0; i < prefabs_count; ++i)
    {
        const sr_3d_prefab_t* prefab = (const sr_3d_prefab_t*)sr_assets_get(assets, SR_ASSETS_TYPE_PREFAB, prefabs[i]);
        const int32_t x = MARGIN + (int32_t)(i % COLUMNS) * (CELL + MARGIN);
        const int32_t y = top + (int32_t)(i / COLUMNS) * (CELL + label + MARGIN);
        sr_backbuffer_t* cell = view_cell(sheet, x, y, CELL, CELL, allocator);
        if (!view_prefab(cell, z_buffer, prefab, allocator)) { return 1; }
        sr_backbuffer_destroy(cell);
        snprintf(line, sizeof(line), "%u nodes, %u animations", (unsigned)prefab->nodes_count, (unsigned)prefab->animations_count);
        view_label(sheet, x, y + CELL + 1, SR_ASSETS_TYPE_PREFAB, prefabs[i], "", line);
    }
    top += (int32_t)view_rows(prefabs_count) * (CELL + label + MARGIN);

    for (uint32_t i = 0; i < meshes_count; ++i)
    {
        const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)sr_assets_get(assets, SR_ASSETS_TYPE_MESH, meshes[i]);
        const int32_t x = MARGIN + (int32_t)(i % COLUMNS) * (CELL + MARGIN);
        const int32_t y = top + (int32_t)(i / COLUMNS) * (CELL + label + MARGIN);
        sr_backbuffer_t* cell = view_cell(sheet, x, y, CELL, CELL, allocator);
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
        view_label(sheet, x, y + CELL + 1, SR_ASSETS_TYPE_MESH, meshes[i], more, line);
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
        view_label(sheet, x, y + CELL + 1, SR_ASSETS_TYPE_SPRITE, sprites[i], more, line);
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
        view_label(sheet, x, y + CELL + 1, SR_ASSETS_TYPE_TEXTURE, textures[i], "", line);
    }
    top += (int32_t)view_rows(textures_count) * (CELL + label + MARGIN);

    for (uint32_t i = 0; i < fonts_count; ++i)
    {
        const sr_font_t* font = (const sr_font_t*)sr_assets_get(assets, SR_ASSETS_TYPE_FONT, fonts[i]);
        snprintf(line, sizeof(line), "%s, 0x%08x: %u to %u, %u apart", view_name(SR_ASSETS_TYPE_FONT, fonts[i]), (unsigned)fonts[i], (unsigned)font->first, (unsigned)font->last, (unsigned)font->y_advance);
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
    sr_3d_z_buffer_destroy(scene_z_buffer);
    sr_3d_z_buffer_destroy(z_buffer);
    sr_backbuffer_destroy(sheet);
    sr_assets_unload(assets);
    printf("%u scenes, %u prefabs, %u meshes, %u sprites, %u textures, %u fonts\n", (unsigned)scenes_count, (unsigned)prefabs_count, (unsigned)meshes_count, (unsigned)sprites_count, (unsigned)textures_count, (unsigned)fonts_count);
    return 0;
}
#define NOTO_SANS_REGULAR_8PT_7B_IMPLEMENTATION
#include "noto_sans_regular_8pt_7b.h"
"""


DUMP = r"""
#define SR_3D_SCENE_IMPLEMENTATION
#include "sr_3d_scene.h"
static const sr_assets_t* assets;

// An asset's name in the ids header, or "?".
static const char* dump_name(sr_assets_type_t type, uint32_t hash)
{
    for (uint32_t i = 0; i < sizeof(names) / sizeof(*names); ++i)
    {
        if (names[i].type == type && names[i].hash == hash) { return names[i].name; }
    }
    return "?";
}
// A type's object at an index in its section.
static const void* dump_object(sr_assets_type_t type, uint32_t index)
{
    const sr_assets_section_t* section = &assets->sections[type];
    return section->objects + (size_t)index * section->object_size;
}
// A type's object by its name and id, or by its index in its section, #0 and on, if it has no id:
// an asset that only others point to has none.
static void dump_asset(sr_assets_type_t type, const void* object)
{
    const sr_assets_section_t* section = &assets->sections[type];
    for (uint32_t i = 0; i < section->ids_count; ++i)
    {
        if (dump_object(type, section->ids[i].index) == object) { printf("%s 0x%08x", dump_name(type, section->ids[i].hash), (unsigned)section->ids[i].hash); return; }
    }
    for (uint32_t i = 0; i < section->count; ++i)
    {
        if (dump_object(type, i) == object) { printf("#%u", (unsigned)i); }
    }
}
// A fixed point value, of one at one, to two places.
static void dump_fixed(int32_t value, int32_t one)
{
    const int64_t magnitude = value < 0 ? -(int64_t)value : (int64_t)value;
    int64_t hundredths = (magnitude * 100 + one / 2) / one;
    printf("%s%d.%02d", value < 0 && hundredths != 0 ? "-" : "", (int)(hundredths / 100), (int)(hundredths % 100));
}
static void dump_vector(const char* what, const int32_t* values, uint32_t count, int32_t one)
{
    printf(", %s (", what);
    for (uint32_t i = 0; i < count; ++i)
    {
        if (i != 0) { printf(" "); }
        dump_fixed(values[i], one);
    }
    printf(")");
}
static void dump_scope(uint32_t scope)
{
    if (scope != 0) { printf(", scope 0x%08x", (unsigned)scope); }
}
static const char* const kinds[] = { "group", "mesh", "sprite", "camera", "light" };
static const char* const light_types[] = { "ambient", "directional", "omni", "spot" };
static const char* const properties[] = { "translation", "rotation", "scale", "visible", "fade", "frame" };

// A prefab's nodes, each under its parent; then its animations.
static void dump_prefab(const sr_3d_prefab_t* prefab)
{
    printf(": %u nodes, %u meshes, %u sprites, %u cameras, %u lights, %u animations\n", (unsigned)prefab->nodes_count, (unsigned)prefab->meshes_count, (unsigned)prefab->sprites_count,
           (unsigned)prefab->cameras_count, (unsigned)prefab->lights_count, (unsigned)prefab->animations_count);
    uint32_t* depths = (uint32_t*)calloc(prefab->nodes_count + 1u, sizeof(uint32_t));
    if (depths == NULL) { exit(1); }
    for (uint32_t i = 1; i < prefab->nodes_count; ++i)
    {
        const sr_3d_node_t* node = &prefab->nodes[i];
        depths[i] = depths[node->parent] + 1u;
        printf("%*s[%u] %s", (int)(depths[i] * 2u), "", (unsigned)i, node->kind <= SR_3D_NODE_KIND_LIGHT ? kinds[node->kind] : "?");
        if (node->kind == SR_3D_NODE_KIND_MESH)
        {
            printf(" ");
            dump_asset(SR_ASSETS_TYPE_MESH, prefab->meshes[node->object]);
        }
        if (node->kind == SR_3D_NODE_KIND_SPRITE)
        {
            printf(" ");
            dump_asset(SR_ASSETS_TYPE_SPRITE, prefab->sprites[node->object]);
        }
        if (node->id != 0)
        {
            const char* name = "?";
            for (uint32_t n = 0; n < sizeof(node_names) / sizeof(*node_names); ++n)
            {
                if (node_names[n].hash == node->id) { name = node_names[n].name; }
            }
            printf(", id %s 0x%08x", name, (unsigned)node->id);
        }
        switch (node->kind)
        {
        case SR_3D_NODE_KIND_SPRITE:
            if (node->frame != 0) { printf(", frame %u", (unsigned)node->frame); }
            break;
        case SR_3D_NODE_KIND_CAMERA:
        {
            const sr_3d_node_camera_t* camera = &prefab->cameras[node->object];
            printf(", %s ", camera->type == SR_3D_PROJECTION_PERSPECTIVE ? "perspective" : "orthographic");
            dump_fixed(camera->fovy, SR_FIXED_1);
            printf(" from ");
            dump_fixed(camera->near, SR_FIXED_1);
            printf(" to ");
            dump_fixed(camera->far, SR_FIXED_1);
            dump_scope(camera->scope);
            break;
        }
        case SR_3D_NODE_KIND_LIGHT:
        {
            const sr_3d_node_light_t* light = &prefab->lights[node->object];
            printf(", %s", light->type <= SR_3D_NODE_LIGHT_SPOT ? light_types[light->type] : "?");
            dump_vector("colour", &light->color.r, 3, SR_FIXED_1);
            dump_scope(light->scope);
            break;
        }
        default: break;
        }
        if (node->scope != 0) { printf(", node scope 0x%08x", (unsigned)node->scope); }
        if ((node->flags & SR_3D_NODE_HIDDEN) != 0) { printf(", hidden"); }
        if ((node->flags & SR_3D_NODE_UNPICKABLE) != 0) { printf(", unpickable"); }
        if ((node->flags & SR_3D_NODE_ON_BONE) != 0) { printf(", on bone %u", (unsigned)node->bone); }
        if ((node->flags & SR_3D_NODE_SKIN_POSED_BY_ANIMATION) != 0) { printf(", skin posed by animation %u", (unsigned)node->animation); }
        if (node->fade != 0) { printf(", fade %u", (unsigned)node->fade); }
        const sr_3d_placement_t* placement = &node->placement;
        if (placement->position[0] != 0 || placement->position[1] != 0 || placement->position[2] != 0) { dump_vector("at", placement->position, 3, SR_FIXED_1); }
        const sr_3d_quaternion_t* q = &placement->rotation;
        if (q->x != 0 || q->y != 0 || q->z != 0) { dump_vector("turned", &q->x, 4, SR_3D_QUATERNION_ONE); }
        const sr_fixed_t* scale = placement->scale;
        const bool unscaled = (scale[0] == 0 && scale[1] == 0 && scale[2] == 0) || (scale[0] == SR_FIXED_1 && scale[1] == SR_FIXED_1 && scale[2] == SR_FIXED_1);
        if (!unscaled) { dump_vector("scaled", scale, 3, SR_FIXED_1); }
        printf("\n");
    }
    free(depths);
    for (uint32_t i = 0; i < prefab->animations_count; ++i)
    {
        const sr_3d_prefab_animation_t* animation = &prefab->animations[i];
        printf("  animation %u on [%u]: %u frames, %u clips", (unsigned)i, (unsigned)animation->node, (unsigned)animation->frames_count, (unsigned)animation->clips_count);
        for (uint32_t c = 0; c < animation->channels_count; ++c)
        {
            const sr_3d_node_channel_t* channel = &animation->channels[c];
            printf("%s[%u] %s", c == 0 ? "; " : ", ", (unsigned)channel->node, channel->property <= SR_3D_NODE_CHANNEL_FRAME ? properties[channel->property] : "?");
        }
        printf("%s\n", animation->channels_count == 0 ? ", its skins'" : "");
    }
}
int main(int argc, char** argv)
{
    if (argc != 2) { return 1; }
    const sr_allocator_t allocator = { .allocate = allocate, .free = deallocate };
    long size;
    assets = load_pack(argv[1], allocator, &size);
    const sr_assets_section_t* sections = assets->sections;
    const char* slash = strrchr(argv[1], '/');
    printf("%s: %u bytes, %u scenes, %u prefabs, %u meshes, %u sprites, %u textures, %u fonts\n", slash != NULL ? slash + 1 : argv[1], (unsigned)size,
           (unsigned)sections[SR_ASSETS_TYPE_SCENE].count, (unsigned)sections[SR_ASSETS_TYPE_PREFAB].count, (unsigned)sections[SR_ASSETS_TYPE_MESH].count,
           (unsigned)sections[SR_ASSETS_TYPE_SPRITE].count, (unsigned)sections[SR_ASSETS_TYPE_TEXTURE].count, (unsigned)sections[SR_ASSETS_TYPE_FONT].count);

    static const char* const clears[] = { "clears nothing", "clears the z-buffer", "clears" };
    for (uint32_t i = 0; i < sections[SR_ASSETS_TYPE_SCENE].count; ++i)
    {
        const sr_3d_scene_t* scene = (const sr_3d_scene_t*)dump_object(SR_ASSETS_TYPE_SCENE, i);
        printf("scene ");
        dump_asset(SR_ASSETS_TYPE_SCENE, scene);
        printf(": environment ");
        if (scene->environment != NULL) { dump_asset(SR_ASSETS_TYPE_PREFAB, scene->environment); } else { printf("none"); }
        if (scene->camera != 0) { printf(", camera [%u]", (unsigned)scene->camera); } else { printf(", no camera"); }
        printf(", %s", scene->clear <= SR_3D_SCENE_CLEAR_COLOR ? clears[scene->clear] : "?");
        if (scene->clear == SR_3D_SCENE_CLEAR_COLOR) { printf(" to %u %u %u", (unsigned)scene->background_color[0], (unsigned)scene->background_color[1], (unsigned)scene->background_color[2]); }
        if (scene->background_image != NULL) { printf(", background image %u x %u", (unsigned)scene->background_image->width, (unsigned)scene->background_image->height); }
        if (scene->fog != NULL)
        {
            printf(", fog %u %u %u from ", (unsigned)scene->fog->color[0], (unsigned)scene->fog->color[1], (unsigned)scene->fog->color[2]);
            dump_fixed(scene->fog->near_distance, SR_FIXED_1);
            printf(" to ");
            dump_fixed(scene->fog->far_distance, SR_FIXED_1);
        }
        printf("\n");
    }
    for (uint32_t i = 0; i < sections[SR_ASSETS_TYPE_PREFAB].count; ++i)
    {
        const sr_3d_prefab_t* prefab = (const sr_3d_prefab_t*)dump_object(SR_ASSETS_TYPE_PREFAB, i);
        printf("prefab ");
        dump_asset(SR_ASSETS_TYPE_PREFAB, prefab);
        dump_prefab(prefab);
    }
    for (uint32_t i = 0; i < sections[SR_ASSETS_TYPE_MESH].count; ++i)
    {
        const sr_3d_mesh_t* mesh = (const sr_3d_mesh_t*)dump_object(SR_ASSETS_TYPE_MESH, i);
        uint32_t triangles = 0;
        for (uint32_t s = 0; s < mesh->submeshes_count; ++s) { triangles += (uint32_t)mesh->submeshes[s].strips_count - 2u * mesh->submeshes[s].strip_lengths_count; }
        printf("mesh ");
        dump_asset(SR_ASSETS_TYPE_MESH, mesh);
        printf(": %u vertices%s%s, %u triangles, %u submeshes", (unsigned)mesh->vertices_count, mesh->normals != NULL ? ", normals" : "", mesh->texcoords0 != NULL ? ", uvs" : "",
               (unsigned)triangles, (unsigned)mesh->submeshes_count);
        if (mesh->skin != NULL) { printf(", skin of %u bones, %u clips", (unsigned)mesh->skin->bones_count, (unsigned)mesh->clips_count); }
        printf("\n");
    }
    for (uint32_t i = 0; i < sections[SR_ASSETS_TYPE_SPRITE].count; ++i)
    {
        const sr_3d_sprite_t* sprite = (const sr_3d_sprite_t*)dump_object(SR_ASSETS_TYPE_SPRITE, i);
        printf("sprite ");
        dump_asset(SR_ASSETS_TYPE_SPRITE, sprite);
        const sr_sprite_sheet_t* sheet = sprite->sheet;
        const sr_backbuffer_t* image = sheet->image;
        const int32_t frame_w = sheet->w != 0 ? sheet->w : image->scissor_x1 - image->scissor_x0 + 1;
        const int32_t frame_h = sheet->w != 0 ? sheet->h : image->scissor_y1 - image->scissor_y0 + 1;
        printf(": %u frames of %d x %d from texture ", sheet->count != 0 ? (unsigned)sheet->count : 1u, (int)frame_w, (int)frame_h);
        dump_asset(SR_ASSETS_TYPE_TEXTURE, image);
        if (sprite->size[0] != 0 || sprite->size[1] != 0) { dump_vector("size", sprite->size, 2, SR_FIXED_1); } else { printf(", unscaled"); }
        printf("\n");
    }
    for (uint32_t i = 0; i < sections[SR_ASSETS_TYPE_TEXTURE].count; ++i)
    {
        const sr_backbuffer_t* texture = (const sr_backbuffer_t*)dump_object(SR_ASSETS_TYPE_TEXTURE, i);
        printf("texture ");
        dump_asset(SR_ASSETS_TYPE_TEXTURE, texture);
        printf(": %u x %u%s%s\n", (unsigned)texture->width, (unsigned)texture->height, (texture->type & sr_backbuffer_type_alpha) != 0 ? ", alpha" : "",
               (texture->type & sr_backbuffer_type_keyed) != 0 ? ", keyed" : "");
    }
    for (uint32_t i = 0; i < sections[SR_ASSETS_TYPE_FONT].count; ++i)
    {
        const sr_font_t* font = (const sr_font_t*)dump_object(SR_ASSETS_TYPE_FONT, i);
        printf("font ");
        dump_asset(SR_ASSETS_TYPE_FONT, font);
        printf(": %u to %u, %u apart\n", (unsigned)font->first, (unsigned)font->last, (unsigned)font->y_advance);
    }
    sr_assets_unload((sr_assets_t*)assets);
    return 0;
}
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


def names_tables(pack, ids, nodes):
    """The C tables of the names of a pack's assets, names[], and if nodes, of its nodes, node_names[],
    from an ids header that make_pack.py or MeshExporter.cs wrote, if given or found; otherwise they
    are empty."""
    if ids is None:
        ids = find_ids(pack)
        if ids is not None:
            print(f"names from {os.path.relpath(ids)}", flush=True)
    names = []
    if ids is not None:
        with open(ids) as f:
            for define, value in re.findall(r"#define\s+(\w+)\s+0x([0-9a-fA-F]{8})u", f.read()):
                names.append((int(value, 16), define))
    # The kind they name, up to the first _MESH_ and so on, then the name.
    kinds = re.compile(r"^.*?_(MESH|TEXTURE|FONT|MATERIAL|CLIP|SHEET|SPRITE|PREFAB|SCENE|NODE)_(.+)$")
    matches = [(value, kinds.match(define)) for value, define in names]
    names = [(value, m.group(1), m.group(2).lower()) for value, m in matches if m]
    # A table can't be empty: an id of 0 names nothing.
    assets = ", ".join(f'{{ SR_ASSETS_TYPE_{kind}, 0x{value:08x}u, "{name}" }}' for value, kind, name in names if kind != "NODE")
    assets = assets or '{ SR_ASSETS_TYPE_MESH, 0, "" }'
    source = "typedef struct { sr_assets_type_t type; uint32_t hash; const char* name; } view_name_t;\n"
    source += f"static const view_name_t names[] = {{ {assets} }};\n"
    if nodes:
        table = ", ".join(f'{{ 0x{value:08x}u, "{name}" }}' for value, kind, name in names if kind == "NODE") or '{ 0, "" }'
        source += "typedef struct { uint32_t hash; const char* name; } node_name_t;\n"
        source += f"static const node_name_t node_names[] = {{ {table} }};\n"
    return source


def dump(pack, ids):
    """Prints what a pack holds: its scenes, each prefab's nodes as a tree and its animations, its
    meshes, sprites, textures and fonts. Names come from its ids header, as for view()."""
    return build_and_run("\n".join(prelude([])) + "\n" + names_tables(pack, ids, True) + LOAD + DUMP, [], [os.path.abspath(pack)])


def view(pack, png, ids, seconds=0.0):
    """Draws a pack's scenes, prefabs, meshes, sprites, named textures and fonts on a sheet, written as a PNG. Names come from
    an ids header that make_pack.py or MeshExporter.cs wrote, if given; otherwise ids stand for them."""
    source = "\n".join(prelude([])) + "\n" + names_tables(pack, ids, False) + LOAD + VIEW
    sys.path.insert(0, os.path.join(REPO, "tools/check"))
    from compare import read_ppm, write_png
    with tempfile.TemporaryDirectory() as folder:
        ppm = os.path.join(folder, "view.ppm")
        result = build_and_run(source, [], [os.path.abspath(pack), ppm, str(int(round(seconds * 4096)))])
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
    if len(sys.argv) in (3, 4) and sys.argv[1] == "--dump":
        sys.exit(dump(sys.argv[2], sys.argv[3] if len(sys.argv) == 4 else None))
    if len(sys.argv) >= 4 and sys.argv[1] == "--view":
        arguments = sys.argv[2:]
        seconds = 0.0
        if "--time" in arguments:
            at = arguments.index("--time")
            seconds = float(arguments[at + 1])
            del arguments[at:at + 2]
        if len(arguments) in (2, 3):
            sys.exit(view(arguments[0], arguments[1], arguments[2] if len(arguments) == 3 else None, seconds))
    if len(sys.argv) >= 4 and sys.argv[1] == "--compare":
        sys.exit(build_and_run(compare_program(os.path.abspath(sys.argv[2]), sys.argv[3:]), sys.argv[3:]))
    arguments = sys.argv[1:]
    names = arguments[:1] == ["--names"]
    if names:
        del arguments[0]
    if len(arguments) < 4:
        sys.exit(__doc__)
    prefix, pack, ids = arguments[0], os.path.abspath(arguments[1]), arguments[2]
    headers = arguments[3:]
    # Without an ids header, its guard is named after the pack.
    ids = None if ids == "-" else os.path.abspath(ids)
    with tempfile.TemporaryDirectory() as folder:
        made = [os.path.join(folder, "pack"), os.path.join(folder, "ids")]
        result = build_and_run(program(prefix, pack, ids or pack, headers, names), headers, made)
        if result == 0:
            os.makedirs(os.path.dirname(pack), exist_ok=True)
            shutil.copyfile(made[0], pack)
            if ids is not None:
                shutil.copyfile(made[1], ids)
    sys.exit(result)


if __name__ == "__main__":
    # Each line as it comes, into a pipe or a file too, for whoever follows the output.
    sys.stdout.reconfigure(line_buffering=True)
    main()
