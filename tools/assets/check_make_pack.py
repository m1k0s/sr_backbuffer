#!/usr/bin/env python3
"""Checks make_pack.py on prefabs and scenes:

    tools/assets/check_make_pack.py

- samples/raid.h, whose raider plays the clips of the mesh whose skin it poses, packs, gives the ids it
  should and is loaded and listed (--dump).
- With --names, samples/raid.h, Ruin Dash's headers and a font's make packs that hold their names, and
  a prefab that is also scenes' environment has its clips named once, for the prefab.
- A header of a listed mesh and sprite, a prefab of two animations and a scene without a camera packs,
  gives the ids it should, its clips' indices named for the prefab and the scene alike, matches itself (--compare), is drawn (--view) and listed (--dump).
- What make_pack.py refuses: a node's name that no node has, a node's id without a name, too few names
  for a prefab's clips, a name for two clips, and a prefab that sr_3d_scene.h wouldn't take. Each says
  so and writes nothing.

Prints each failure, and exits 1 if there was one. Python's standard library only.
"""

import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
RAID = [os.path.join(REPO, "tools/assets/samples/raid.h"), os.path.join(REPO, "apps/content/meshes/character_male_g.h")]
sys.path.insert(0, os.path.join(REPO, "tools/assets"))
from make_pack import build_objects

# @DOOR@ and @LAMP@ are filled in with the hashes of their names.
HEADER = """
#ifndef SAMPLE_H_
#define SAMPLE_H_
#include "sr_3d_scene.h"
#define SAMPLE_MESHES(X) X(block)
#define SAMPLE_SPRITES(X) X(flame)
#define SAMPLE_PREFABS(X) \\
    X(house)
#define SAMPLE_SCENES(X) X(street)
#define SAMPLE_NODE_NAMES "door", "lamp"
#define HOUSE_PREFAB_CLIP_NAMES "shut", "open", "lit"
#define STREET_SCENE_CLIP_NAMES "closed", "ajar", "glow"
extern const sr_3d_mesh_t block_mesh;
extern const sr_3d_sprite_t flame_sprite;
extern const sr_3d_prefab_t house_prefab;
extern const sr_3d_scene_t street_scene;
#endif
#if defined(SAMPLE_IMPLEMENTATION) && !defined(SAMPLE_IMPLEMENTED_)
#define SAMPLE_IMPLEMENTED_
static const int16_t block_positions[] = { -16384, -16384, 0, 16384, -16384, 0, 0, 16384, 0 };
static const uint16_t block_strips[] = { 0, 1, 2 };
static const uint16_t block_lengths[] = { 3 };
static const sr_3d_submesh_t block_submesh = { .strips = block_strips, .strips_count = 3, .strip_lengths = block_lengths, .strip_lengths_count = 1 };
const sr_3d_mesh_t block_mesh = { .positions = block_positions, .vertices_count = 3, .positions_range_log2 = 1,
    .positions_extents = { SR_FIXED_1, SR_FIXED_1, 0 }, .color = { 200, 100, 50, 255 }, .submeshes = &block_submesh, .submeshes_count = 1 };
static const sr_pixel_t flame_pixels[] = { SR_PIXEL_WHITE, SR_PIXEL_BLACK, SR_PIXEL_BLACK, SR_PIXEL_WHITE };
static const sr_backbuffer_t flame_image = { .buffer = (uint8_t*)flame_pixels, .width = 2, .height = 2, .pitch = 2 * sizeof(sr_pixel_t),
    .scissor_x1 = 1, .scissor_y1 = 1, .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_external) };
static const sr_sprite_sheet_t flame_sheet = { .image = &flame_image };
const sr_3d_sprite_t flame_sprite = { .sheet = &flame_sheet, .size = { SR_FIXED_1, SR_FIXED_1 } };
static const sr_3d_mesh_t* const house_meshes[] = { &block_mesh };
static const sr_3d_sprite_t* const house_sprites[] = { &flame_sprite };
static const sr_3d_node_t house_nodes[] =
{
    { .kind = SR_3D_NODE_KIND_GROUP },
    { .id = @DOOR@, .kind = SR_3D_NODE_KIND_MESH },
    { .id = @LAMP@, .parent = 1, .kind = SR_3D_NODE_KIND_SPRITE },
    { .kind = SR_3D_NODE_KIND_PARTICLES },
};
static const sr_3d_node_particles_t house_particles = { .emitter = { .sprite = &flame_sprite, .rate = SR_INT32_TO_FIXED(8), .lifetime = SR_FIXED_1, .velocity = { 0, SR_FIXED_1, 0 } }, .burst = 3 };
static const sr_3d_node_channel_t door_channel = { 1, SR_3D_NODE_CHANNEL_VISIBLE, 0 };
static const sr_3d_node_channel_t lamp_channel = { 2, SR_3D_NODE_CHANNEL_FADE, 0 };
static const int32_t house_frames[] = { 1, 1 };
static const sr_3d_animation_clip_t house_clips[] = { { .frames_per_second = SR_FIXED_1, .frames_count = 1 }, { .frames_per_second = SR_FIXED_1, .first_frame = 1, .frames_count = 1 } };
static const sr_3d_prefab_animation_t house_animations[] =
{
    { .channels = &door_channel, .frames = house_frames, .clips = house_clips, .channels_count = 1, .values_count = 1, .frames_count = 2, .clips_count = 2, .node = 1 },
    { .channels = &lamp_channel, .frames = house_frames, .clips = house_clips, .channels_count = 1, .values_count = 1, .frames_count = 2, .clips_count = 1, .node = 2 },
};
const sr_3d_prefab_t house_prefab = { .nodes = house_nodes, .meshes = house_meshes, .sprites = house_sprites, .animations = house_animations, .particles = &house_particles, .particles_count = 1,
    .nodes_count = 4, .meshes_count = 1, .sprites_count = 1, .animations_count = 2 };
static const sr_3d_fog_t street_fog = { { 10, 20, 30 }, SR_FIXED_1, SR_INT32_TO_FIXED(40) };
const sr_3d_scene_t street_scene = { .environment = &house_prefab, .background_image = &flame_image, .fog = &street_fog, .clear = SR_3D_SCENE_CLEAR_COLOR };
#endif
"""

failures = []


def check(condition, what):
    if not condition:
        failures.append(what)


def hash_of(name):
    """sr_assets_hash()."""
    value = 2166136261
    for byte in name.encode():
        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
    return f"0x{value:08x}u"


def make_pack(*arguments):
    result = subprocess.run([sys.executable, os.path.join(REPO, "tools/assets/make_pack.py"), *arguments], capture_output=True, text=True)
    return result.returncode, result.stdout + result.stderr


def read(path):
    with open(path, "rb") as f:
        return f.read()


REFUSALS = (
    ("a node's name that no node has", '"door", "lamp"', '"door", "lamp", "lmap"', 'no node has the id of "lmap"'),
    ("a node's id without a name", '"door", "lamp"', '"door"', "is no listed name's"),
    ("too few clip names", '"shut", "open", "lit"', '"shut", "open"', "3 clips to name, but names for 2"),
    ("a name for two clips", '"shut", "open", "lit"', '"shut", "lit", "lit"', "S_PREFAB_HOUSE_CLIP_LIT would stand for two things"),
    ("a parent after its child", ".parent = 1", ".parent = 2", "a parent that isn't before it (2)"),
)


def sample():
    return HEADER.replace("@DOOR@", hash_of("door")).replace("@LAMP@", hash_of("lamp"))


def make_sample(folder, text):
    """Packs a sample header written into a folder: its status, output, and the paths it has."""
    header, pack, ids = (os.path.join(folder, name) for name in ("sample.h", "sample.srpack", "sample_ids.h"))
    with open(header, "w") as f:
        f.write(text)
    status, output = make_pack("S", pack, ids, header)
    return status, output, header, pack, ids


def check_refusal(folder, refusal):
    what, old, new, message = refusal
    check(sample().count(old) == 1, f"{what}: the sample has changed")
    status, output, _, pack, ids = make_sample(folder, sample().replace(old, new))
    check(status != 0 and message in output, f"{what} isn't refused:\n{output}")
    check(not os.path.exists(pack) and not os.path.exists(ids), f"{what} leaves a pack or an ids header")


def check_raid(folder):
    pack, ids = os.path.join(folder, "raid.srpack"), os.path.join(folder, "raid_assets.h")
    status, output = make_pack("RAID", pack, ids, *RAID)
    check(status == 0, f"samples/raid.h isn't packed:\n{output}")
    if status != 0:
        return
    defines = {line.split()[1]: line.split()[2] for line in read(ids).decode().splitlines() if line.startswith("#define") and len(line.split()) == 3}
    expected = {"RAID_PREFAB_RAIDER": hash_of("raider"), "RAID_SCENE_YARD": hash_of("yard"), "RAID_NODE_HAND": hash_of("hand"), "RAID_PREFAB_GATE_CLIP_OPENING": "1",
                "RAID_PREFAB_RAIDER_CLIP_IDLE": "0", "RAID_PREFAB_RAIDER_CLIP_WALK": "2", "RAID_PREFAB_RAIDER_CLIP_EMOTE_YES": "8"}
    wrong = {name: defines.get(name) for name, value in expected.items() if defines.get(name) != value}
    check(not wrong, f"samples/raid.h's ids are wrong: {wrong}")
    status, output = make_pack("--dump", pack, ids)
    lines = ("skin posed by animation 0", "on bone 5", "animation 0 on [0]: 0 frames, 0 clips, its skins'")
    check(status == 0 and all(line in output for line in lines), f"samples/raid.h's dump misses one of {lines}:\n{output}")


def check_names(folder):
    """Packs made with --names, each with some names it must hold."""
    ruin_dash_folder = os.path.join(REPO, "apps/ruin_dash/make_pack_reference")
    ruin_dash = sorted(os.path.join(ruin_dash_folder, name) for name in os.listdir(ruin_dash_folder) if name.endswith(".h"))
    # The font make_pack.c draws its labels with, which it must not clash with.
    ruin_dash.append(os.path.join(REPO, "apps/content/fonts/noto_sans_regular_8pt_7b.h"))
    packs = (("RAID", "raid.srpack", RAID, (b"hand", b"gate/opening", b"character_male_g/walk", b"yard")),
             ("RUIN_DASH", "ruin_dash.srpack", ruin_dash, (b"tent", b"character_archer", b"noto_sans_regular_8pt_7b")))
    for prefix, name, headers, names in packs:
        pack = os.path.join(folder, name)
        status, output = make_pack("--names", prefix, pack, "-", *headers)
        check(status == 0, f"{name} isn't made with --names:\n{output}")
        if status != 0:
            continue
        made = read(pack)
        for wanted in names:
            check(b"\0" + wanted + b"\0" in made, f"{name}, made with --names, has no name {wanted.decode()}")


def check_repeated_clip_names(folder):
    # Two animations' clips of one name, as those that play together on a node have, in a prefab that
    # is also a scene's environment.
    header, pack = os.path.join(folder, "sample.h"), os.path.join(folder, "repeated.srpack")
    with open(header, "w") as f:
        f.write(sample().replace('"shut", "open", "lit"', '"shut", "open", "shut"'))
    status, output = make_pack("--names", "S", pack, "-", header)
    check(status == 0, f"clips of one name in two animations aren't packed with --names:\n{output}")
    if status == 0:
        made = read(pack)
        check(b"\0house/shut\0" in made and b"\0house/2/shut\0" in made, "clips of one name in two animations aren't house/shut and house/2/shut")
        check(b"\0street\0" in made and b"\0street/" not in made, "a listed prefab's clips are named again for the scene it is the environment of")


def check_shared_environment(folder):
    # The prefab unlisted, and the environment of two scenes: its clips are named for the first.
    header, pack = os.path.join(folder, "sample.h"), os.path.join(folder, "shared.srpack")
    with open(header, "w") as f:
        f.write(sample().replace("#define SAMPLE_PREFABS(X) \\\n    X(house)\n", "").replace("X(street)", "X(street) X(alley)")
                .replace("const sr_3d_scene_t street_scene = {", "const sr_3d_scene_t alley_scene = { .environment = &house_prefab };\nconst sr_3d_scene_t street_scene = {"))
    status, output = make_pack("--names", "S", pack, "-", header)
    check(status == 0, f"two scenes of one environment aren't packed with --names:\n{output}")
    if status == 0:
        made = read(pack)
        check(b"\0alley\0" in made and b"\0street/glow\0" in made and b"\0alley/" not in made, "the clips of two scenes' environment aren't named once, for the first")


def check_sample(folder):
    good = sample()
    status, output, header, pack, ids = make_sample(folder, good)
    check(status == 0, f"the sample isn't packed:\n{output}")
    if status != 0:
        return
    defines = {line.split()[1]: line.split()[2] for line in read(ids).decode().splitlines() if line.startswith("#define") and len(line.split()) == 3}
    expected = {"S_MESH_BLOCK": hash_of("block"), "S_SPRITE_FLAME": hash_of("flame"), "S_PREFAB_HOUSE": hash_of("house"), "S_SCENE_STREET": hash_of("street"),
                "S_NODE_DOOR": hash_of("door"), "S_NODE_LAMP": hash_of("lamp"),
                "S_PREFAB_HOUSE_CLIP_SHUT": "0", "S_PREFAB_HOUSE_CLIP_OPEN": "1", "S_PREFAB_HOUSE_CLIP_LIT": "0",
                "S_SCENE_STREET_CLIP_CLOSED": "0", "S_SCENE_STREET_CLIP_AJAR": "1", "S_SCENE_STREET_CLIP_GLOW": "0"}
    check(defines == expected, f"the sample's ids are {defines}")
    status, output = make_pack("--compare", pack, header)
    check(status == 0, f"the sample's pack doesn't match it:\n{output}")
    with open(header, "w") as f:
        f.write(good.replace("{ 10, 20, 30 }", "{ 10, 20, 31 }").replace("house_frames[] = { 1, 1 }", "house_frames[] = { 1, 0 }").replace(".burst = 3", ".burst = 4"))
    status, output = make_pack("--compare", pack, header)
    check(status != 0 and "street: the fog differs" in output and "house: an animation differs" in output and "house: the particles differs" in output, f"--compare misses a difference:\n{output}")
    png = os.path.join(folder, "sample.png")
    status, output = make_pack("--view", pack, png, "--time", "0.5")
    check(status == 0 and os.path.exists(png) and "1 scenes, 1 prefabs, 1 meshes, 1 sprites" in output, f"the sample isn't drawn:\n{output}")
    status, output = make_pack("--dump", pack, ids)
    lines = (f"scene street {hash_of('street')[:-1]}: environment house", f"  [1] mesh block {hash_of('block')[:-1]}, id door {hash_of('door')[:-1]}",
             f"    [2] sprite flame {hash_of('flame')[:-1]}, id lamp", f"  [3] particles of flame {hash_of('flame')[:-1]}", "rate 8.00, burst 3, capacity 0, lifetime 1.00", "  animation 1 on [2]: 2 frames, 1 clips; [2] fade", "sprite flame")
    check(status == 0 and all(line in output for line in lines), f"the sample's dump misses one of {lines}:\n{output}")


def main():
    checks = [check_raid, check_names, check_repeated_clip_names, check_shared_environment, check_sample] + [lambda folder, refusal=refusal: check_refusal(folder, refusal) for refusal in REFUSALS]
    with tempfile.TemporaryDirectory() as folder:
        folders = [os.path.join(folder, str(i)) for i in range(len(checks))]
        for path in folders:
            os.mkdir(path)
        # The libraries and make_pack.c once for every run, with or without ccache.
        objects = os.path.join(folder, "objects")
        build_objects(objects)
        os.environ["MAKE_PACK_OBJECTS"] = objects
        with ThreadPoolExecutor(max_workers=os.cpu_count()) as pool:
            list(pool.map(lambda pair: pair[0](pair[1]), zip(checks, folders)))
    for failure in failures:
        print(f"check_make_pack: {failure}")
    if failures:
        sys.exit(1)
    print("check_make_pack: all passed")


if __name__ == "__main__":
    sys.stdout.reconfigure(line_buffering=True)
    main()
