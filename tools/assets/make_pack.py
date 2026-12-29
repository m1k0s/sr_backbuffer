#!/usr/bin/env python3
"""Makes an asset pack (lib/sr_assets) of generated headers of meshes, fonts, prefabs and scenes, with
the header of its ids.

    tools/assets/make_pack.py [--names] PREFIX PACK IDS HEADER...
    tools/assets/make_pack.py FOREST apps/forest/resources/forest.srpack \\
        apps/forest/forest_assets.h apps/content/meshes/character_male_g.h apps/forest/meshes/*.h
    tools/assets/make_pack.py RUIN_DASH apps/ruin_dash/resources/ruin_dash_fonts.srpack \\
        apps/ruin_dash/ruin_dash_fonts.h apps/content/fonts/minogram_6x10.h \\
        apps/content/fonts/noto_sans_mono_regular_13pt_7b.h apps/content/fonts/font8x8_basic.h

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
        tools/assets/samples/raid.h apps/content/meshes/character_male_g.h

It writes a C file that includes the headers and lists their assets, builds it with make_pack.c, which
does the rest, with the host's compiler (cc, or CC) in the boards' pixel format,
SR_PIXEL_RGB565_SWAPPED, so that the textures' pixels go in unchanged, and runs it. make_pack.c and
the libraries build with tools/build's program, through ccache if it is there; MAKE_PACK_OBJECTS in
the environment names a folder where build_objects() has built them already, as check_make_pack.py
does for its many runs. Run it again when a header changes; commit both outputs.

    tools/assets/make_pack.py --compare PACK HEADER...

checks a pack, such as one MeshExporter.cs's Export Asset Pack (Flattened) wrote, against the headers of
the same meshes and fonts: each, found by its name, must hold what its header does, a mesh's
submeshes' materials, their textures' pixels and its clips included, a sprite's sheet and its
image, a font's glyphs and image, a prefab's nodes, animations and what it holds, and a scene's
environment. It prints what differs.

    tools/assets/make_pack.py --view PACK PNG [IDS] [--time SECONDS] [--xrgb8888]

draws a pack on a sheet, a PNG or by its name a .ppm, as a board's pixel format shows it, or XRGB8888 if asked: each mesh lit in a cell, its bounding
box filling it, tipped towards the camera and turned to show its -z side (a Unity export's front)
and its right; each sprite's first frame scaled to a cell; each named texture scaled to a cell;
each font's characters from space to '~'. Above them, each scene across the sheet, through its own
camera; and each prefab in a cell, as a mesh is, lit by its own lights, or as a mesh is without any but ambient ones. Both are as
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

It builds with the desktop builds' warnings as errors, so a header that an app would
fail to compile fails here too.
"""

import os
import re
import shutil
import subprocess
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
# The boards' pixel format.
PIXEL_FORMAT = "-DSR_PIXEL_RGB565_SWAPPED"
# What is the same for every pack: make_pack.c holds sr_assets.h's implementation.
SOURCES = ("tools/assets/make_pack.c", "apps/shared/sr_backbuffer_implementation.c", "apps/shared/sr_3d_implementation.c",
           "apps/shared/sr_3d_scene_implementation.c")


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


def tables(headers):
    """The C file that make_pack.c is linked with: make_pack.h's tables of the headers' assets, and
    the headers' data."""
    lines = ['#include "make_pack.h"', '#include "sr_3d_scene.h"']
    for header in headers:
        lines.append(f"#define {header_name(header).upper()}_IMPLEMENTATION")
        lines.append(f'#include "{os.path.abspath(header)}"')
    clip_names = []
    assets = []

    def add_with_clips(kind, name, macro):
        """Adds a mesh, a prefab or a scene, with its clips' names if its header has their macro."""
        array = f"clip_names_{len(clip_names)}"
        clip_names.append("\n".join([
            f"#if defined({macro})",
            f"static const char* const {array}[] = {{ {macro} }};",
            f"#define {array.upper()} {array}, sizeof({array}) / sizeof(*{array})",
            "#else",
            f"#define {array.upper()} NULL, 0",
            "#endif",
        ]))
        assets.append(f'    {{ SR_ASSETS_TYPE_{kind.upper()}, "{name}", &{name}_{kind}, {array.upper()} }},')

    for header in headers:
        name = header_name(header)
        upper = name.upper()
        if is_font(header):
            assets.append(f'    {{ SR_ASSETS_TYPE_FONT, "{name}", &{name}, NULL, 0 }},')
            continue
        for kind, macro in (("mesh", "MESHES"), ("sprite", "SPRITES")):
            assets += [
                f"#if defined({upper}_{macro})",
                f"#define MAKE_PACK_ASSET(asset) {{ SR_ASSETS_TYPE_{kind.upper()}, #asset, &asset##_{kind}, NULL, 0 }},",
                f"    {upper}_{macro}(MAKE_PACK_ASSET)",
                "#undef MAKE_PACK_ASSET",
                "#endif",
            ]
        assets.append(f"#if {is_one_mesh(header)}")
        add_with_clips("mesh", name, f"{upper}_CLIP_NAMES")
        assets.append("#endif")
    for header in headers:
        for prefab in listed(header, "PREFABS"):
            add_with_clips("prefab", prefab, f"{prefab.upper()}_PREFAB_CLIP_NAMES")
    for header in headers:
        for scene in listed(header, "SCENES"):
            add_with_clips("scene", scene, f"{scene.upper()}_SCENE_CLIP_NAMES")
    lines += clip_names
    lines += ["const make_pack_asset_t make_pack_assets[] =", "{", *assets, "    { SR_ASSETS_TYPE_MESH, NULL, NULL, NULL, 0 }", "};"]
    lines += ["const char* const make_pack_node_names[] =", "{"]
    for header in headers:
        macro = f"{header_name(header).upper()}_NODE_NAMES"
        lines += [f"#if defined({macro})", f"    {macro},", "#endif"]
    lines += ["    NULL", "};"]
    return "\n".join(lines) + "\n"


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


def write_names(path, pack, ids):
    """Writes the file of the names of a pack's assets and nodes that make_pack.c reads, from an ids
    header that make_pack.py or MeshExporter.cs wrote, if given or found; otherwise it is empty."""
    if ids is None:
        ids = find_ids(pack)
        if ids is not None:
            print(f"names from {os.path.relpath(ids)}", flush=True)
    names = []
    if ids is not None:
        with open(ids) as f:
            names = re.findall(r"#define\s+(\w+)\s+0x([0-9a-fA-F]{8})u", f.read())
    # The kind they name, up to the first _MESH_ and so on, then the name.
    kinds = re.compile(r"^.*?_(MESH|TEXTURE|FONT|MATERIAL|CLIP|SHEET|SPRITE|PREFAB|SCENE|NODE)_(.+)$")
    with open(path, "w") as f:
        for define, value in names:
            match = kinds.match(define)
            if match:
                f.write(f"{match.group(1)} {value} {match.group(2).lower()}\n")


def dump(pack, ids):
    """Prints what a pack holds: its scenes, each prefab's nodes as a tree and its animations, its
    meshes, sprites, textures and fonts. Names come from its ids header, as for view()."""
    with tempfile.TemporaryDirectory() as folder:
        names = os.path.join(folder, "names")
        write_names(names, pack, ids)
        return build_and_run([], ["dump", os.path.abspath(pack), names])


def view(pack, png, ids, seconds=0.0):
    """Draws a pack's scenes, prefabs, meshes, sprites, named textures and fonts on a sheet, written as a PNG. Names come from
    an ids header that make_pack.py or MeshExporter.cs wrote, if given; otherwise ids stand for them."""
    sys.path.insert(0, os.path.join(REPO, "tools/check"))
    from compare import read_ppm, write_png
    with tempfile.TemporaryDirectory() as folder:
        ppm, names = png if png.endswith(".ppm") else os.path.join(folder, "view.ppm"), os.path.join(folder, "names")
        write_names(names, pack, ids)
        result = build_and_run([], ["view", os.path.abspath(pack), ppm, names, str(int(round(seconds * 4096)))])
        if result == 0 and ppm != png:
            write_png(png, *read_ppm(ppm))
        return result


def warnings():
    """The desktop builds' warnings (platforms/desktop/build_flags.txt), as errors: the headers are
    generated, and an app compiles them with these."""
    with open(os.path.join(REPO, "platforms/desktop/build_flags.txt")) as f:
        flags = [line.strip() for line in f if line.startswith("-W")]
    return ["-Wall", "-Wextra", "-Werror", *flags]


def build_objects(folder):
    """Builds make_pack.c and the libraries, which don't depend on the headers, into the folder, with
    tools/build's program: through ccache, if it is there."""
    build = subprocess.run([os.path.join(REPO, "tools/build/bootstrap.sh")], stdout=subprocess.PIPE, text=True)
    if build.returncode != 0 or subprocess.run([build.stdout.strip(), "objects", "--out", folder, PIXEL_FORMAT, *SOURCES], stdout=subprocess.DEVNULL).returncode != 0:
        sys.exit("make_pack: make_pack.c doesn't build")


def build_and_run(headers, arguments):
    """Runs make_pack.c with the headers' assets: its exit status."""
    with tempfile.TemporaryDirectory() as folder:
        objects = os.environ.get("MAKE_PACK_OBJECTS")
        if not objects:
            objects = os.path.join(folder, "objects")
            build_objects(objects)
        source = os.path.join(folder, "tables.c")
        with open(source, "w") as f:
            f.write(tables(headers))
        includes = [f"-I{os.path.join(REPO, path)}" for path in ("tools/assets", "lib/backbuffer", "lib/sr_3d", "lib/sr_3d_scene", "lib/sr_assets", "apps/content/fonts")]
        includes += sorted({f"-I{os.path.dirname(os.path.abspath(h))}" for h in headers})
        binary = os.path.join(folder, "make_pack")
        compiler = os.environ.get("CC", "cc")
        libraries = sorted(os.path.join(objects, name) for name in os.listdir(objects) if name.endswith(".o"))
        if subprocess.run([compiler, "-std=gnu99", "-O1", PIXEL_FORMAT, *warnings(), *includes, "-o", binary, source, *libraries, "-lm", "-pthread"]).returncode != 0:
            sys.exit("make_pack: the headers don't compile cleanly")
        return subprocess.run([binary, *arguments]).returncode


def main():
    if len(sys.argv) in (3, 4) and sys.argv[1] == "--dump":
        sys.exit(dump(sys.argv[2], sys.argv[3] if len(sys.argv) == 4 else None))
    if len(sys.argv) >= 4 and sys.argv[1] == "--view":
        arguments = sys.argv[2:]
        seconds = 0.0
        if "--xrgb8888" in arguments:
            arguments.remove("--xrgb8888")
            global PIXEL_FORMAT
            PIXEL_FORMAT = "-DSR_PIXEL_XRGB8888"
        if "--time" in arguments:
            at = arguments.index("--time")
            seconds = float(arguments[at + 1])
            del arguments[at:at + 2]
        if len(arguments) in (2, 3):
            sys.exit(view(arguments[0], arguments[1], arguments[2] if len(arguments) == 3 else None, seconds))
    if len(sys.argv) >= 4 and sys.argv[1] == "--compare":
        sys.exit(build_and_run(sys.argv[3:], ["compare", os.path.abspath(sys.argv[2])]))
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
        guard = header_name(ids or pack).upper() + "_H_"
        result = build_and_run(headers, ["make", prefix, "1" if names else "0", *made, os.path.basename(pack), guard])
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
