#!/usr/bin/env python3
"""Converts M3G (JSR 184) files to headers of a scene or a prefab, with its meshes and sprites, which
tools/assets/make_pack.py packs.

    tools/assets/m3g_to_header.py [--flatten | --fold] [--scale S] [--tolerance T] [--out FOLDER] FILE.m3g...
    tools/assets/m3g_to_header.py --out build/m3g ~/content/sphere.m3g
    tools/assets/make_pack.py SPHERE build/m3g/sphere.srpack build/m3g/sphere_assets.h build/m3g/sphere.h

Each FILE.m3g becomes <name>.h, <name> its file name as an identifier in lower case. Its node tree,
from every root object, becomes an sr_3d_prefab_t: with a World, the environment of an
sr_3d_scene_t <name>_scene, which <NAME>_SCENES(X) lists; without one, <name>_prefab, which
<NAME>_PREFABS(X) lists. Both are defined where <NAME>_IMPLEMENTATION is.

- Nodes: Group, World, the meshes, Sprite3D, Camera and Light, one sr_3d_node_t each, their translation,
  orientation and scale its placement. A node whose general matrix leaves a shear, which no
  placement holds, is two: its transform's singular value decomposition, the outer node turned
  and scaled, the inner turned, holding its object and children. Rendering and picking turned off
  hide it and make it unpickable, and its alpha factor is its fade. Its scope is its scope, -1
  being 0, and one of 0 hides it and makes it unpickable, as no camera, light or pick reaches it.
- Groups that nothing finds, changes or hangs from are folded away, their transforms multiplied
  into their children's, as each node costs a draw its placing: one without a userID, with
  default alpha, rendering, picking and scope, not animated, aligned, a bone or in a skeleton, and
  with children whose placements the product still holds. --fold folds those with userIDs too,
  but for a group without children, a placeholder.
- Ids: a userID's name, from the Swerve Author name table in the header object's authoring
  string, or else id<userID>; its sr_assets_hash() is the node's id, and <NAME>_NODE_NAMES lists
  the names for make_pack.py. Names whose defines there would be the same, as names that differ
  in case alone, are renamed <name>_2 and on.
- Meshes, in their node's space: a mesh the same as one before is that one. <NAME>_MESHES(X)
  lists them, X(<mesh>) each, and declares const sr_3d_mesh_t <mesh>_mesh. A SkinnedMesh is its
  pose as stored, its skeleton nodes below it.
- Sprites, as below, placed at their node's position; the prefab's sprites are <NAME>_SPRITES(X)'s.
- Cameras: perspective and parallel, the World's active one the scene's camera. The aspect is the
  viewport's.
- Lights: every one, its colour times its intensity.
- Animated cameras and lights: a camera's field of view (or height) and its planes, and a light's
  colour and intensity, become channels as a node's own do. A light's attenuation, spot angle and
  exponent keep their values as stored.
- The World's Background: the scene's clear and colour, and its image cropped as M3G crops it,
  repeated or the colour outside the image, the image's alpha over the colour.
- Fog: the scene's is the one most submeshes use; exponential fog becomes linear.
- Layers: an Appearance's is its material's and its sprite's.
- Animation: each AnimationController is a clip, as content holds a character's actions, each on
  a controller of its own over the same nodes: such controllers are a clip group's clips, played
  one at a time, each on its own timeline, sampled as below with the group's others left out.
  Controllers that share no node, or no property of one, play together as one clip.
  <NAME>_PREFAB_CLIP_NAMES (or _SCENE_) names the clips, after their controllers' userIDs or else
  clip<k>, for make_pack.py's clip indices. A node's animated translation, orientation, scale,
  visibility, alpha factor and picking become channels (sr_3d_node_channel_t) of what changes, the node
  placed as at its first clip's start: a mesh moved whole has no skin and keeps its positions'
  precision. Each node keeps the key frames that a blend of their neighbours doesn't reproduce
  within --tolerance of its subtree's size, and a group's nodes are merged into one animation while
  that costs at most MERGE_BUDGET more values, as each costs time every frame. A group of one
  clip's animations are each played on the first of their nodes; a group of several's are all
  played on its nodes' nearest common ancestor, so that one sr_3d_world_node_play() switches them
  all. A SkinnedMesh whose
  bones move has a skin in its node's space with its group's clips, posed by its group's
  animation (SR_3D_NODE_SKIN_POSED_BY_ANIMATION), or with none one of its own.
- Animation of materials and textures: channels of each submesh drawn with them, on every node of
  its mesh. A Material's emissive, specular and, untextured, diffuse colours, its shininess and,
  where it blends, its alpha; a Texture2D's translation and scale, as the material's
  texcoord_offset and texcoord_scale. The rest of the texture's transform is baked into the
  texture coordinates. They play in their controllers' clips where those are a character's
  actions, or last as long; otherwise in clips of their own, as a texture may scroll round many
  times while the nodes that its controller drives move once. A texture that turns keeps its
  transform as stored, and a textured Material its diffuse colour, which is its mesh's.
- A channel, a node's or a surface's, whose values only jump, as a flipbook's, is stepped
  (SR_3D_NODE_CHANNEL_STEPPED), with a key frame at each jump. One that blends too, as a scroll that
  jumps back at its end, has two key frames half a millisecond apart there.

--flatten flattens the scene instead, as for a caller without scenes: every Mesh the file's root
objects reach, rendering enabled or animated, becomes an sr_3d mesh in the root's space, its nodes'
transforms baked into its positions and normals, and alpha factors into materials and sprites.
The header lists them in <NAME>_MESHES(X) and holds no scene or prefab. The rest of this text
holds for both, but where it says flattened.

A mesh is named <name>_id<userID> when its userID is non-zero and no other mesh's, else
<name>_n<its object index>. Meshes share the file's textures and materials, so a pack holds each once.

Sprites: each Sprite3D the root objects reach, with an appearance and a crop that isn't empty,
becomes an sr_3d_sprite_t, those alike shared, the header listing them in <NAME>_SPRITES(X) and
declaring const sr_3d_sprite_t <sprite>_sprite, named as a mesh is after the first node it draws
for. Its image is a texture as a mesh's is, by its CompositingMode's blending and alpha
threshold; its crop is a sheet of that texture, or where the crop reaches past the image or is
mirrored, an image of the crop, cut out outside the image as M3G does. A scaled sprite's size is
1 by 1 (times --scale), which its node scales as it is drawn, or flattened its node's x and y axes'
lengths in the root's space; an unscaled one's is { 0, 0 }. It is anchored at
its centre, and its depth test and write and BLEND_ALPHA_ADD are its compositing. Flattened,
nothing places sprites: <NAME>_SPRITES(X) lists them by layer, those that blend last in each, the
node's alpha factor as stored multiplies their alpha where they blend, and their nodes' positions
and animation are dropped. Crop animation is dropped: the corpus's slides the crop by fractions
of a texel, which no sheet's frames hold.

Kept: positions, normals, the first texture unit's coordinates (with its texture transform),
vertex and default colours, triangle strips, materials, culling, shading, perspective correction,
depth test, depth write, colour write, depth offset, textures (repeat or clamp; modulate or
replace) and blending (alpha and alpha add). A Material's emissive colour is multiplied by a
texture or vertex colours, as sr_3d lights them. Its ambient colour is dropped: ambient lights
multiply its diffuse colour, as sr_3d has no other. A MorphingMesh is its base with its targets blended in at their initial weights.

Blending: a texture is an opaque, keyed or alpha pixmap by its alpha (texture_kind() has the
table). Graded alpha on an appearance that blends makes an alpha pixmap, its colour premultiplied
and error-diffused for 565; 0 and 255 alone a key, which needs no read of what is behind; and
alpha on one that doesn't blend is keyed at the alpha threshold, or ignored without one, as M3G
does. A blending appearance's constant alpha (the Material's diffuse alpha, or without lighting
or with colour tracking the alpha the vertex colours share), flattened times the node's alpha
factor and its ancestors', becomes the material's transparency, unless a replacing texture's own alpha takes
its place. BLEND_ALPHA_ADD becomes SR_3D_BLEND_ADD. A mesh's submeshes are drawn by layer, its
opaque ones before its blended ones in each. tools/assets/check_m3g.py checks these choices.

Animation, flattened, and of a scene's skins: a mesh that a node's animated translation,
orientation, scale or visibility moves, or a SkinnedMesh whose bones move, gets a skin
(sr_3d_skin_t). Flattened, it has one clip, the world time from 0 as M3G's animate() plays it:
every AnimationController, each track's weight, its KeyframeSequence's repeat mode and
interpolation. In a scene, it has a clip for each of its clip group's, sampled alike. A clip loops if every track does, over the
period they share; else it plays until the last change and holds. A moved mesh is one bone; a
SkinnedMesh has a bone for each node its transforms reference and one for its own node, which
moves the vertices on no bone, each vertex on its two heaviest. A SkinnedMesh's positions are its
pose as stored, or a hidden node's first visible pose; a moved mesh's are its largest visible
pose; a hidden node's bones shrink to nothing. The sequences are sampled every SAMPLE_MS and the
frames kept are those a blend of their neighbours doesn't reproduce within --tolerance of the
mesh's size (0.005). Flattened, each clip plays in step with the file's others. A bone's
translations are in the positions' steps, so a mesh that travels far has coarser positions; one
that 16-bit steps can't reach, or a bone scaled by 8 or more, leaves the mesh as stored.

Approximated or dropped, each said once a file: modulate blending (drawn opaque; a texture's
alpha under the threshold, or 128, becomes the chroma key), vertex colours' alpha where it
varies, the decal, blend and add texture functions (modulate), further texture units,
non-uniform scales in skins' animation (uniform), animation of anything but nodes' transforms,
visibility and in a scene alpha factors, materials, textures, cameras and lights' colours (flattened,
these keep their values as stored; morph weights, lights' spot angles and exponents, sprites' crops), flattened a
sprite's size as its node's scale is animated, sprites that write no colour, node alignment, and in a scene
fogs but one. Flattened, sprites' places, fog, cameras, lights and backgrounds are dropped too,
and a node scaled to nothing however it is animated is skipped.

--scale multiplies every position, for a scene too large for 16-bit positions (2^16 steps
across each mesh); in a scene, the world is scaled whole: translations, cameras' planes and
heights, fog and attenuation too.

Python's standard library only. External references are followed: M3G files (their first root
object) and 8-bit PNGs.
"""

import heapq
import math
import os
import re
import struct
import sys
import zlib

SIGNATURES = (b"\xabJSR184\xbb\r\n\x1a\n", b"\xbbSWERVE\xab\r\n\x1a\n")

# Object types (M3G file format, section 12).
HEADER, ANIMATION_CONTROLLER, ANIMATION_TRACK, APPEARANCE, BACKGROUND, CAMERA, COMPOSITING_MODE, FOG, \
    POLYGON_MODE, GROUP, IMAGE2D, TRIANGLE_STRIP_ARRAY, LIGHT, MATERIAL, MESH, MORPHING_MESH, SKINNED_MESH, \
    TEXTURE2D, SPRITE3D, KEYFRAME_SEQUENCE, VERTEX_ARRAY, VERTEX_BUFFER, WORLD = range(23)
EXTERNAL_REFERENCE = 255

# The API's constants.
BLEND_ALPHA, BLEND_ALPHA_ADD, BLEND_MODULATE, BLEND_MODULATE_X2, BLEND_REPLACE = 64, 65, 66, 67, 68
CULL_BACK, CULL_FRONT, CULL_NONE = 160, 161, 162
SHADE_FLAT = 164
WINDING_CW = 169
FUNC_ADD, FUNC_BLEND, FUNC_DECAL, FUNC_MODULATE, FUNC_REPLACE = 224, 225, 226, 227, 228
WRAP_REPEAT = 241
IMAGE_ALPHA, IMAGE_LUMINANCE, IMAGE_LUMINANCE_ALPHA, IMAGE_RGB, IMAGE_RGBA = 96, 97, 98, 99, 100
LIGHT_AMBIENT, LIGHT_DIRECTIONAL, LIGHT_OMNI, LIGHT_SPOT = 128, 129, 130, 131
PROJECTION_GENERIC, PROJECTION_PARALLEL, PROJECTION_PERSPECTIVE = 48, 49, 50
FOG_EXPONENTIAL, FOG_LINEAR = 80, 81
IMAGE_BORDER, IMAGE_REPEAT = 32, 33
INTERPOLATE_LINEAR, INTERPOLATE_SLERP, INTERPOLATE_SPLINE, INTERPOLATE_SQUAD, INTERPOLATE_STEP = 176, 177, 178, 179, 180
REPEAT_LOOP = 193
PROPERTY_ALPHA, PROPERTY_COLOR = 256, 258
PROPERTY_FAR_DISTANCE, PROPERTY_FIELD_OF_VIEW, PROPERTY_INTENSITY, PROPERTY_NEAR_DISTANCE = 263, 264, 265, 267
PROPERTY_DIFFUSE_COLOR, PROPERTY_EMISSIVE_COLOR, PROPERTY_SHININESS, PROPERTY_SPECULAR_COLOR = 261, 262, 271, 272
PROPERTY_MORPH_WEIGHTS, PROPERTY_ORIENTATION, PROPERTY_PICKABILITY = 266, 268, 269
PROPERTY_SCALE, PROPERTY_TRANSLATION, PROPERTY_VISIBILITY = 270, 275, 276
PROPERTY_NAMES = {256: "alpha", 257: "ambient colour", 258: "colour", 259: "crop", 260: "density",
                  261: "diffuse colour", 262: "emissive colour", 263: "far distance", 264: "field of view",
                  265: "intensity", 266: "morph weights", 267: "near distance", 271: "shininess",
                  272: "specular colour", 273: "spot angle", 274: "spot exponent"}

FIXED_ONE = 4096  # 1 << SR_FIXED_SHIFT
MAX_ANIMATION_MS = 300000.0  # How much of an animation is sampled.
SAMPLE_MS = 16.0  # How often an animation is sampled, at most, before frames are picked.
TOLERANCE = 0.005  # How far a vertex may stray from its sample, as a share of its mesh's size, as frames are picked.
SAME_TIME = 1e-6  # Times nearer than this, in milliseconds, are the same: speeds leave rounding errors.
TEXCOORD_MAX_TEXELS = 1 << 19


class M3GError(Exception):
    pass


class ReachError(M3GError):
    """A mesh's positions or its bones' translations that 16-bit steps can't reach, or a bone's
    scale that a skin can't hold."""


class Reader:
    def __init__(self, data):
        self.data = data
        self.at = 0

    def take(self, fmt):
        values = struct.unpack_from("<" + fmt, self.data, self.at)
        self.at += struct.calcsize("<" + fmt)
        return values

    def one(self, fmt):
        return self.take(fmt)[0]

    def floats(self, n):
        return list(self.take(f"{n}f"))

    def bytes(self, n):
        value = self.data[self.at:self.at + n]
        if len(value) != n:
            raise M3GError("an object ends early")
        self.at += n
        return value

    def array(self, fmt):
        n = self.one("I")
        return list(self.take(f"{n}{fmt}")) if n else []

    def string(self):
        end = self.data.index(b"\0", self.at)
        value = self.data[self.at:end].decode("utf-8", "replace")
        self.at = end + 1
        return value


# --- Parsing --------------------------------------------------------------------------------

def identity():
    return [1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0]


def multiply(a, b):
    """a * b, 4x4 row-major, for column vectors (M3G's Transform)."""
    b0, b1, b2, b3, b4, b5, b6, b7, b8, b9, b10, b11, b12, b13, b14, b15 = b
    out = []
    for r in (0, 4, 8, 12):
        x, y, z, w = a[r], a[r + 1], a[r + 2], a[r + 3]
        out += [x * b0 + y * b4 + z * b8 + w * b12, x * b1 + y * b5 + z * b9 + w * b13,
                x * b2 + y * b6 + z * b10 + w * b14, x * b3 + y * b7 + z * b11 + w * b15]
    return out


def rotation(angle, axis):
    if angle == 0.0:
        return identity()
    length = math.sqrt(sum(a * a for a in axis))
    if length == 0.0:
        raise M3GError("a rotation about a zero axis")
    x, y, z = (a / length for a in axis)
    c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    t = 1.0 - c
    return [t * x * x + c, t * x * y - s * z, t * x * z + s * y, 0.0,
            t * x * y + s * z, t * y * y + c, t * y * z - s * x, 0.0,
            t * x * z - s * y, t * y * z + s * x, t * z * z + c, 0.0,
            0.0, 0.0, 0.0, 1.0]


def read_object3d(r, o):
    o["user_id"] = r.one("I")
    o["tracks"] = [i for i in r.array("I") if i]
    o["refs"] = list(o["tracks"])
    o["parameters"] = {}
    for _ in range(r.one("I")):
        key = r.one("I")
        o["parameters"][key] = r.bytes(r.one("I"))


def read_transformable(r, o):
    """Its components, which animation replaces, and its transform from them: T R S M."""
    read_object3d(r, o)
    o["translation"], o["scale"], o["orientation"], o["matrix"] = (0.0, 0.0, 0.0), (1.0, 1.0, 1.0), None, None
    m = identity()
    if r.one("B"):
        o["translation"] = r.floats(3)
        o["scale"] = r.floats(3)
        angle = r.one("f")
        axis = r.floats(3)
        o["orientation"] = (angle, axis)
        translate = identity()
        translate[3], translate[7], translate[11] = o["translation"]
        scale = identity()
        scale[0], scale[5], scale[10] = o["scale"]
        m = multiply(multiply(translate, rotation(angle, axis)), scale)
    if r.one("B"):
        o["matrix"] = list(r.floats(16))
        m = multiply(m, o["matrix"])
    o["transform"] = m


def read_node(r, o):
    read_transformable(r, o)
    o["rendering"], o["picking"], o["alpha_factor"], o["scope"] = r.take("BBBI")
    o["aligned"] = bool(r.one("B"))
    if o["aligned"]:
        _, _, z_ref, y_ref = r.take("BBII")
        o["refs"] += [z_ref, y_ref]


def read_mesh(r, o):
    read_node(r, o)
    o["vertex_buffer"] = r.one("I")
    o["submeshes"] = [r.take("II") for _ in range(r.one("I"))]
    o["refs"] += [o["vertex_buffer"]] + [i for pair in o["submeshes"] for i in pair]


def parse_object(kind, data):
    r = Reader(data)
    o = {"kind": kind, "refs": []}
    if kind == HEADER:
        o["version"] = r.take("BB")
        o["has_external_references"] = r.one("B")
        r.take("II")
        o["authoring"] = r.data[r.at:].split(b"\0")[0]
    elif kind == EXTERNAL_REFERENCE:
        o["uri"] = r.string()
    elif kind in (GROUP, WORLD):
        read_node(r, o)
        o["children"] = r.array("I")
        o["refs"] += o["children"]
        if kind == WORLD:
            o["camera"], o["background"] = r.take("II")
            o["refs"] += [o["camera"], o["background"]]
    elif kind == CAMERA:
        read_node(r, o)
        o["projection"] = r.one("B")
        if o["projection"] == PROJECTION_GENERIC:
            o["projection_matrix"] = r.floats(16)
        else:
            o["fovy"], o["aspect"], o["near"], o["far"] = r.take("ffff")
    elif kind == LIGHT:
        read_node(r, o)
        o["attenuation"] = r.take("fff")
        o["color"] = r.take("BBB")
        o["mode"] = r.one("B")
        o["intensity"] = r.one("f")
        o["spot_angle"], o["spot_exponent"] = r.take("ff")
    elif kind == MESH:
        read_mesh(r, o)
    elif kind == SKINNED_MESH:
        read_mesh(r, o)
        o["skeleton"] = r.one("I")
        o["refs"].append(o["skeleton"])
        # Each: the bone's node, its first vertex, how many and their weight.
        o["bones"] = [r.take("IIIi") for _ in range(r.one("I"))]
        o["refs"] += [b[0] for b in o["bones"]]
    elif kind == MORPHING_MESH:
        read_mesh(r, o)
        # Each: the target's vertex buffer and its initial weight.
        o["targets"] = [r.take("If") for _ in range(r.one("I"))]
        o["refs"] += [t[0] for t in o["targets"]]
    elif kind == SPRITE3D:
        read_node(r, o)
        o["image"], o["appearance"] = r.take("II")
        o["refs"] += [o["image"], o["appearance"]]
        o["scaled"] = r.one("B")
        o["crop"] = r.take("iiii")  # x, y, width, height; a negative width or height flips.
    elif kind == APPEARANCE:
        read_object3d(r, o)
        o["layer"] = r.one("B")
        o["compositing_mode"], o["fog"], o["polygon_mode"], o["material"] = r.take("IIII")
        o["textures"] = r.array("I")
        o["refs"] += [o["compositing_mode"], o["fog"], o["polygon_mode"], o["material"]] + o["textures"]
    elif kind == COMPOSITING_MODE:
        read_object3d(r, o)
        o["depth_test"], o["depth_write"], o["color_write"], _, o["blending"], o["alpha_threshold"] = r.take("BBBBBB")
        o["depth_offset_factor"], o["depth_offset_units"] = r.take("ff")
    elif kind == POLYGON_MODE:
        read_object3d(r, o)
        o["culling"], o["shading"], o["winding"], _, _, o["perspective_correction"] = r.take("BBBBBB")
    elif kind == MATERIAL:
        read_object3d(r, o)
        o["ambient"] = r.take("BBB")
        o["diffuse"] = r.take("BBBB")
        o["emissive"] = r.take("BBB")
        o["specular"] = r.take("BBB")
        o["shininess"] = r.one("f")
        o["tracking"] = r.one("B")
    elif kind == TEXTURE2D:
        read_transformable(r, o)
        o["image"] = r.one("I")
        o["refs"].append(o["image"])
        o["blend_color"] = r.take("BBB")
        o["blending"], o["wrap_s"], o["wrap_t"], _, _ = r.take("BBBBB")
    elif kind == IMAGE2D:
        read_object3d(r, o)
        o["format"], mutable, o["width"], o["height"] = r.take("BBII")
        if mutable:
            o["pixels"] = None
        else:
            o["palette"] = r.bytes(r.one("I"))
            o["pixels"] = r.bytes(r.one("I"))
    elif kind == VERTEX_ARRAY:
        read_object3d(r, o)
        size, count, encoding, vertices = r.take("BBBH")
        fmt = "b" if size == 1 else "h"
        values = list(r.take(f"{vertices * count}{fmt}"))
        if encoding == 1:
            bits = 8 * size
            accumulator = [0] * count
            for i in range(len(values)):
                c = i % count
                v = (accumulator[c] + values[i]) & ((1 << bits) - 1)
                accumulator[c] = v
                values[i] = v - (1 << bits) if v >= 1 << (bits - 1) else v
        o["component_size"], o["components"], o["vertices"], o["values"] = size, count, vertices, values
    elif kind == VERTEX_BUFFER:
        read_object3d(r, o)
        o["default_color"] = r.take("BBBB")
        o["positions"] = r.one("I")
        o["position_bias"] = r.floats(3)
        o["position_scale"] = r.one("f")
        o["normals"], o["colors"] = r.take("II")
        o["texcoords"] = []
        for _ in range(r.one("I")):
            array = r.one("I")
            bias = r.floats(3)
            o["texcoords"].append((array, bias, r.one("f")))
        o["refs"] += [o["positions"], o["normals"], o["colors"]] + [t[0] for t in o["texcoords"]]
    elif kind == TRIANGLE_STRIP_ARRAY:
        read_object3d(r, o)
        encoding = r.one("B")
        if encoding < 128:
            start = r.one({0: "I", 1: "B", 2: "H"}[encoding])
            lengths = r.array("I")
            o["indices"] = list(range(start, start + sum(lengths)))
        else:
            o["indices"] = r.array({128: "I", 129: "B", 130: "H"}[encoding])
            lengths = r.array("I")
        o["lengths"] = lengths
    elif kind == ANIMATION_TRACK:
        read_object3d(r, o)
        o["sequence"], o["controller"], o["property"] = r.take("III")
        o["refs"] += [o["sequence"], o["controller"]]
    elif kind == ANIMATION_CONTROLLER:
        read_object3d(r, o)
        o["speed"], o["weight"], o["active_start"], o["active_end"], o["reference_sequence_time"], o["reference_world_time"] = r.take("ffiifi")
    elif kind == KEYFRAME_SEQUENCE:
        read_object3d(r, o)
        o["interpolation"], o["repeat"], encoding = r.take("BBB")
        o["duration"], o["valid_first"], o["valid_last"], components, count = r.take("IIIII")
        keys = []
        if encoding == 0:
            for _ in range(count):
                keys.append((r.one("i"), r.floats(components)))
        else:
            bias, scale = r.floats(components), r.floats(components)
            fmt, top = ("B", 255.0) if encoding == 1 else ("H", 65535.0)
            for _ in range(count):
                time = r.one("i")
                keys.append((time, tuple(bias[c] + scale[c] * v / top for c, v in enumerate(r.take(f"{components}{fmt}")))))
        o["keys"] = keys
    elif kind == FOG:
        read_object3d(r, o)
        o["color"] = r.take("BBB")
        o["mode"] = r.one("B")
        if o["mode"] == FOG_EXPONENTIAL:
            o["density"] = r.one("f")
        else:
            o["near"], o["far"] = r.take("ff")
    elif kind == BACKGROUND:
        read_object3d(r, o)
        o["color"] = r.take("BBBB")
        o["image"] = r.one("I")
        o["refs"].append(o["image"])
        o["repeat_x"], o["repeat_y"] = (mode == IMAGE_REPEAT for mode in r.take("BB"))
        o["crop"] = r.take("iiii")
        o["depth_clear"], o["color_clear"] = (bool(b) for b in r.take("BB"))
    else:
        o["unknown"] = True
    o["refs"] = [i for i in o["refs"] if i]
    return o


def read_png(path):
    """An 8-bit PNG (any colour type, palettes of 1 to 8 bits, not interlaced) as an Image2D object."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise M3GError(f"{path} isn't a PNG")
    at, idat, palette, alpha = 8, b"", b"", b""
    while at < len(data):
        length, chunk = struct.unpack_from(">I4s", data, at)
        body = data[at + 8:at + 8 + length]
        at += 12 + length
        if chunk == b"IHDR":
            width, height, depth, color_type, _, _, interlace = struct.unpack(">IIBBBBB", body)
        elif chunk == b"PLTE":
            palette = body
        elif chunk == b"tRNS":
            alpha = body
        elif chunk == b"IDAT":
            idat += body
    if interlace or (depth != 8 and color_type != 3) or depth > 8:
        raise M3GError(f"{path}: interlaced or 16-bit PNGs aren't read")
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[color_type]
    stride = (width * channels * depth + 7) // 8
    raw = zlib.decompress(idat)
    bpp = max(1, channels * depth // 8)
    rows, previous = [], bytearray(stride)
    for y in range(height):
        kind = raw[y * (stride + 1)]
        row = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = row[i - bpp] if i >= bpp else 0
            b = previous[i]
            c = previous[i - bpp] if i >= bpp else 0
            if kind == 1:
                row[i] = (row[i] + a) & 255
            elif kind == 2:
                row[i] = (row[i] + b) & 255
            elif kind == 3:
                row[i] = (row[i] + (a + b) // 2) & 255
            elif kind == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                row[i] = (row[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append(row)
        previous = row
    pixels = bytearray()
    for row in rows:
        if color_type == 3:
            per_byte = 8 // depth
            for x in range(width):
                index = (row[x // per_byte] >> (8 - depth * (x % per_byte + 1))) & ((1 << depth) - 1)
                pixels += palette[index * 3:index * 3 + 3] + bytes([alpha[index] if index < len(alpha) else 255])
        elif color_type == 0:
            for v in row:
                pixels += bytes([v, v, v, 255])
        elif color_type == 4:
            for x in range(width):
                pixels += bytes([row[2 * x]] * 3 + [row[2 * x + 1]])
        elif color_type == 2:
            for x in range(width):
                pixels += row[3 * x:3 * x + 3] + b"\xff"
        else:
            pixels += row
    return {"kind": IMAGE2D, "refs": [], "user_id": 0, "format": IMAGE_RGBA, "width": width, "height": height,
            "palette": b"", "pixels": bytes(pixels)}


def read_m3g(path, warn, depth=0):
    """The file's objects, object index i at [i] ([0] is None)."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:12] not in SIGNATURES:
        raise M3GError("not an M3G file")
    objects = [None]
    at = 12
    while at < len(data):
        compression, total, uncompressed = struct.unpack_from("<BII", data, at)
        body = data[at + 9:at + total - 4]
        at += total
        if compression == 1:
            body = zlib.decompress(body)
        elif compression != 0:
            raise M3GError(f"compression scheme {compression}")
        i = 0
        while i < len(body):
            kind, length = struct.unpack_from("<BI", body, i)
            content = body[i + 5:i + 5 + length]
            i += 5 + length
            o = parse_object(kind, content)
            if o.get("unknown"):
                warn(f"object type {kind} (an extension) skipped")
            if kind == EXTERNAL_REFERENCE:
                target = os.path.join(os.path.dirname(path), o["uri"])
                try:
                    if o["uri"].lower().endswith(".png"):
                        o = read_png(target)
                    elif depth < 8:
                        others = read_m3g(target, warn, depth + 1)
                        o = others[root_indices(others)[0]]
                        o["external"] = others
                    else:
                        raise M3GError("external references nest too deep")
                except (OSError, M3GError, IndexError, zlib.error, struct.error) as e:
                    warn(f"external reference {o['uri']} not loaded: {e}")
                    o = {"kind": EXTERNAL_REFERENCE, "refs": [], "missing": True}
            objects.append(o)
    return objects


def root_indices(objects):
    referenced = set()
    for o in objects[1:]:
        referenced.update(o["refs"])
    return [i for i, o in enumerate(objects) if o is not None and i not in referenced and o["kind"] not in (HEADER, EXTERNAL_REFERENCE)]


# --- Flattening -----------------------------------------------------------------------------

def get(objects, index):
    """objects[index], or None for a null reference, one out of range or a reference not loaded.
    An object of an externally referenced file indexes that file's objects."""
    if not index or index >= len(objects):
        return None
    o = objects[index]
    return None if o is None or o.get("missing") else o


def walk(objects, index, chain, out, sprites, warn, seen):
    """Every Mesh reachable from objects[index] that renders, or that an animation may show, into
    out, and every Sprite3D into sprites: (node, its file's objects, the nodes from the root down
    to it, each with its file's objects)."""
    o = get(objects, index)
    if o is None or id(o) in seen:
        return
    seen.add(id(o))
    if "external" in o:
        objects = o["external"]
    kind = o["kind"]
    if kind not in (GROUP, WORLD, MESH, SKINNED_MESH, MORPHING_MESH, SPRITE3D):
        return
    if not o["rendering"] and not any(t["property"] == PROPERTY_VISIBILITY for t in node_tracks(o, objects)):
        return
    chain = chain + [(o, objects)]
    if kind in (GROUP, WORLD):
        for child in o["children"]:
            walk(objects, child, chain, out, sprites, warn, seen)
    elif kind in (MESH, SKINNED_MESH, MORPHING_MESH):
        if kind == SKINNED_MESH:
            walk(objects, o["skeleton"], chain, out, sprites, warn, seen)
        out.append((o, objects, chain))
    else:
        sprites.append((o, objects, chain))


# --- Animation ------------------------------------------------------------------------------

def node_tracks(o, objects):
    """An object's animation tracks that a controller drives: M3G ignores the others."""
    tracks = []
    for index in o.get("tracks", ()):
        track = get(objects, index)
        if track is None or track["kind"] != ANIMATION_TRACK:
            continue
        sequence, controller = get(objects, track["sequence"]), get(objects, track["controller"])
        if sequence is None or controller is None or not sequence["keys"]:
            continue
        tracks.append({"property": track["property"], "sequence": sequence, "controller": controller})
    return tracks


def quaternion_from_angle_axis(angle, axis):
    length = math.sqrt(sum(a * a for a in axis))
    if angle == 0.0 or length == 0.0:
        return (0.0, 0.0, 0.0, 1.0)
    s = math.sin(math.radians(angle) / 2.0) / length
    return (axis[0] * s, axis[1] * s, axis[2] * s, math.cos(math.radians(angle) / 2.0))


def quaternion_matrix(q):
    length = math.sqrt(sum(c * c for c in q))
    if length == 0.0:
        return identity()
    x, y, z, w = (c / length for c in q)
    return [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 0.0,
            2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 0.0,
            2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y), 0.0,
            0.0, 0.0, 0.0, 1.0]


def quaternion_multiply(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by,
            aw * by + ay * bw + az * bx - ax * bz,
            aw * bz + az * bw + ax * by - ay * bx,
            aw * bw - ax * bx - ay * by - az * bz)


def quaternion_log_difference(a, b):
    """log(inverse(a) b), the turn from a to b as a vector of half its angle about its axis, which
    goes the long way round where a and b point apart, as slerp(..., short=False) does."""
    d = quaternion_multiply((-a[0], -a[1], -a[2], a[3]), b)
    length = math.sqrt(sum(c * c for c in d)) or 1.0
    x, y, z, w = (c / length for c in d)
    sine = math.sqrt(x * x + y * y + z * z)
    factor = math.atan2(sine, w) / sine if sine > 1e-12 else 1.0
    return (x * factor, y * factor, z * factor)


def quaternion_exp(v):
    angle = math.sqrt(sum(c * c for c in v))
    factor = math.sin(angle) / angle if angle > 1e-12 else 1.0
    return (v[0] * factor, v[1] * factor, v[2] * factor, math.cos(angle))


def slerp(a, b, s, short=True):
    """From a to b by a share s of the arc between them: the short way round, or with short False
    the long way where they point apart (cosine below 0), as M3G's squad takes its quaternions."""
    dot = sum(a[k] * b[k] for k in range(4))
    if short and dot < 0.0:
        b, dot = tuple(-c for c in b), -dot
    if abs(dot) > 0.9995:
        q = [a[k] + (b[k] - a[k]) * s for k in range(4)]
    else:
        theta = math.acos(dot)
        wa, wb = math.sin((1.0 - s) * theta) / math.sin(theta), math.sin(s * theta) / math.sin(theta)
        q = [a[k] * wa + b[k] * wb for k in range(4)]
    length = math.sqrt(sum(c * c for c in q)) or 1.0
    return tuple(c / length for c in q)


def sequence_value(sequence, time):
    """A KeyframeSequence's value at a time of its own, in milliseconds."""
    keys = sequence["keys"]
    first, last = sequence["valid_first"], sequence["valid_last"]
    if first <= last < len(keys):
        keys = keys[first:last + 1]
    n = len(keys)
    duration = sequence["duration"]
    loops = sequence["repeat"] == REPEAT_LOOP and duration > 0
    if loops:
        time %= duration
        if duration - time < SAME_TIME:
            time = 0.0

    def key(j):
        # Key frame j, from -1 to n: a looping sequence's wrap round, a duration before or after.
        if loops:
            t, v = keys[j % n]
            return t + duration * (j // n), v
        return keys[min(max(j, 0), n - 1)]

    if n == 1:
        return keys[0][1]
    if not loops and time < keys[0][0]:
        return keys[0][1]
    if not loops and time >= keys[-1][0] - SAME_TIME:
        return keys[-1][1]
    j = -1
    while j + 1 < n and key(j + 1)[0] <= time + SAME_TIME:
        j += 1
    if not loops:
        j = max(j, 0)
    (t0, v0), (t1, v1) = key(j), key(j + 1)
    s = max(time - t0, 0.0) / (t1 - t0) if t1 > t0 else 0.0
    kind = sequence["interpolation"]
    if kind == INTERPOLATE_STEP:
        return v0
    if kind == INTERPOLATE_SLERP and len(v0) == 4:
        return slerp(v0, v1, s)
    if kind == INTERPOLATE_SQUAD and len(v0) == 4:
        # M3G's squad: the spline's tangents, scaled by the spans either side of their key frame,
        # as quaternions a_i = q_i exp((F+ T_i - L+) / 2) and b_i = q_i exp((L- - F- T_i) / 2),
        # L- and L+ the turns into and out of q_i, T_i their mean. A sequence that doesn't loop
        # has no tangents at its ends. Quaternions are taken as stored, never negated, as M3G does.
        def intermediate(i, outgoing):
            (ta, va), (tb, vb), (tc, vc) = key(i - 1), key(i), key(i + 1)
            into, out = quaternion_log_difference(va, vb), quaternion_log_difference(vb, vc)
            before, after = tb - ta, tc - tb
            factor = 0.0
            if (loops or 0 < i < n - 1) and before + after > 0:
                factor = (after if outgoing else before) / (before + after)
            if outgoing:
                v = [(factor * (into[c] + out[c]) - out[c]) / 2.0 for c in range(3)]
            else:
                v = [(into[c] - factor * (into[c] + out[c])) / 2.0 for c in range(3)]
            return quaternion_multiply(vb, quaternion_exp(v))
        a, b = intermediate(j, True), intermediate(j + 1, False)
        return slerp(slerp(v0, v1, s, False), slerp(a, b, s, False), 2.0 * s * (1.0 - s), False)
    if kind in (INTERPOLATE_SPLINE, INTERPOLATE_SQUAD):
        # M3G's Catmull-Rom spline, each tangent scaled by the spans either side of its key frame;
        # a sequence that doesn't loop has none at its ends.
        def tangent(i, outgoing):
            if not loops and (i <= 0 or i >= n - 1):
                return [0.0] * len(v0)
            (ta, va), (tb, _), (tc, vc) = key(i - 1), key(i), key(i + 1)
            before, after = tb - ta, tc - tb
            if before + after <= 0:
                return [0.0] * len(v0)
            factor = 2.0 * (after if outgoing else before) / (before + after)
            return [(vc[c] - va[c]) / 2.0 * factor for c in range(len(v0))]
        out_tangent, in_tangent = tangent(j, True), tangent(j + 1, False)
        s2, s3 = s * s, s * s * s
        h00, h10, h01, h11 = 2 * s3 - 3 * s2 + 1, s3 - 2 * s2 + s, -2 * s3 + 3 * s2, s3 - s2
        return tuple(h00 * v0[c] + h10 * out_tangent[c] + h01 * v1[c] + h11 * in_tangent[c] for c in range(len(v0)))
    return tuple(v0[c] + (v1[c] - v0[c]) * s for c in range(len(v0)))


def track_weight(track, time):
    """A track's weight at a world time, 0 where its controller is inactive, and its sequence's time."""
    c = track["controller"]
    if c["active_start"] != c["active_end"] and not c["active_start"] <= time < c["active_end"]:
        return 0.0, 0.0
    return c["weight"], c["reference_sequence_time"] + c["speed"] * (time - c["reference_world_time"])


MUTED = set()  # The ids of the controllers animated() leaves out: the other clips of the one sampled.


def sample_clip(muted):
    """Makes animated() leave out the controllers whose ids are in muted, as a clip is sampled alone."""
    if MUTED != set(muted):
        MUTED.clear()
        MUTED.update(muted)
        LOCAL_TRANSFORMS.clear()


def animated(o, objects, time, warn):
    """A node's components at a world time, as M3G's animate() leaves them: each property a track
    drives is the weighted sum of its tracks' values, orientations renormalised; or None for each
    no track drives, and for time None. Tracks of MUTED controllers are left out."""
    values = {}
    if time is None:
        return values
    for track in node_tracks(o, objects):
        if id(track["controller"]) in MUTED:
            continue
        weight, sequence_time = track_weight(track, time)
        if weight == 0.0:
            continue
        v = sequence_value(track["sequence"], sequence_time)
        total = values.setdefault(track["property"], [0.0] * len(v))
        if len(total) != len(v):
            continue
        for c in range(len(v)):
            total[c] += weight * v[c]
    return values


LOCAL_TRANSFORMS = {}  # (id(node), time) -> local_transform(), as every mesh and bone below a node asks.


def local_transform(o, objects, time, warn):
    """A node's transform at a world time (None: as stored), T R S M, and whether it is visible."""
    key = (id(o), time)
    if key not in LOCAL_TRANSFORMS:
        LOCAL_TRANSFORMS[key] = node_transform(o, objects, time, warn)
    return LOCAL_TRANSFORMS[key]


def node_transform(o, objects, time, warn):
    values = animated(o, objects, time, warn)
    visible = values[PROPERTY_VISIBILITY][0] >= 0.5 if PROPERTY_VISIBILITY in values else bool(o.get("rendering", 1))
    if not values:
        return o["transform"], visible
    t = values.get(PROPERTY_TRANSLATION, o["translation"])
    s = values.get(PROPERTY_SCALE, o["scale"])
    if len(s) == 1:
        s = (s[0], s[0], s[0])
    if PROPERTY_ORIENTATION in values:
        r = quaternion_matrix(values[PROPERTY_ORIENTATION])
    elif o["orientation"] is not None:
        r = rotation(*o["orientation"])
    else:
        r = identity()
    m = identity()
    m[3], m[7], m[11] = t[:3]
    scale = identity()
    scale[0], scale[5], scale[10] = s[:3]
    m = multiply(multiply(m, r), scale)
    if o["matrix"] is not None:
        m = multiply(m, o["matrix"])
    return m, visible


def chain_transform(top, chain, time, warn):
    """The transform from the last node of a chain to the root's space at a world time, and
    whether every node of it is visible."""
    m, visible = top, True
    for o, objects in chain:
        local, shown = local_transform(o, objects, time, warn)
        m = multiply(m, local)
        visible = visible and shown
    return m, visible


def chain_tracks(chain):
    return [t for o, objects in chain for t in node_tracks(o, objects)]


# What any node's channels animate: the properties of its own that sr_3d_node_channel_t holds.
CHANNEL_PROPERTIES = (PROPERTY_TRANSLATION, PROPERTY_ORIENTATION, PROPERTY_SCALE, PROPERTY_VISIBILITY, PROPERTY_ALPHA, PROPERTY_PICKABILITY)
CAMERA_PROPERTIES = (PROPERTY_FIELD_OF_VIEW, PROPERTY_NEAR_DISTANCE, PROPERTY_FAR_DISTANCE)
LIGHT_PROPERTIES = (PROPERTY_COLOR, PROPERTY_INTENSITY)


def channel_properties(o):
    """What a node's channels animate: with those of any node, a camera's or a light's own, unless
    it is of a kind that is dropped."""
    if o["kind"] == CAMERA and o["projection"] != PROJECTION_GENERIC:
        return CHANNEL_PROPERTIES + CAMERA_PROPERTIES
    if o["kind"] == LIGHT and node_light_type(o["mode"]) is not None:
        return CHANNEL_PROPERTIES + LIGHT_PROPERTIES
    return CHANNEL_PROPERTIES


# Likewise what sr_3d_node_channel_t holds of a surface: a Material, or a Texture2D's transform.
SURFACE_PROPERTIES = {
    MATERIAL: (PROPERTY_ALPHA, PROPERTY_DIFFUSE_COLOR, PROPERTY_EMISSIVE_COLOR, PROPERTY_SPECULAR_COLOR, PROPERTY_SHININESS),
    TEXTURE2D: (PROPERTY_TRANSLATION, PROPERTY_SCALE, PROPERTY_ORIENTATION),
}
COLOR_TOLERANCE = 2.0 / 255.0  # How far a blend of a material's colours or transparency, or a light's colour, may stray from its sample.
FOVY_TOLERANCE, PLANE_TOLERANCE = 0.002, 0.01  # Likewise a camera's field of view and planes, as shares of their least.


def surface_tracks(o, objects):
    return [t for t in node_tracks(o, objects) if t["property"] in SURFACE_PROPERTIES[o["kind"]]]


def node_components(o, objects, time):
    """A node's translation, orientation (a unit quaternion), scale, visibility, alpha factor (0 to
    1) and picking at a world time, as M3G's animate() leaves them; those no track drives as
    stored."""
    values = animated(o, objects, time, None)
    t = tuple(values.get(PROPERTY_TRANSLATION, o["translation"]))[:3]
    if PROPERTY_ORIENTATION in values:
        q = values[PROPERTY_ORIENTATION]
        length = math.sqrt(sum(c * c for c in q))
        q = tuple(c / length for c in q) if length > 0.0 else (0.0, 0.0, 0.0, 1.0)
    elif o["orientation"] is not None:
        q = quaternion_from_angle_axis(*o["orientation"])
    else:
        q = (0.0, 0.0, 0.0, 1.0)
    s = tuple(values.get(PROPERTY_SCALE, o["scale"]))
    s = (s[0], s[0], s[0]) if len(s) == 1 else s[:3]
    visible = values[PROPERTY_VISIBILITY][0] >= 0.5 if PROPERTY_VISIBILITY in values else bool(o.get("rendering", 1))
    alpha = min(max(values[PROPERTY_ALPHA][0], 0.0), 1.0) if PROPERTY_ALPHA in values else o.get("alpha_factor", 255) / 255.0
    pickable = values[PROPERTY_PICKABILITY][0] >= 0.5 if PROPERTY_PICKABILITY in values else bool(o.get("picking", 1))
    return t, q, s, visible, alpha, pickable


def trs_matrix(t, q, s):
    """T R S: a placement's transform."""
    m = quaternion_matrix(q)
    for r in range(3):
        for c in range(3):
            m[r * 4 + c] *= s[c]
        m[r * 4 + 3] = t[r]
    return m


def jumps(sequence):
    """The indices of a KeyframeSequence's key frames whose value replaces another at the same
    time, as where a scroll from 0 to 1 loops."""
    keys = sequence["keys"]
    loops = sequence["repeat"] == REPEAT_LOOP and sequence["duration"] > 0
    found = {i for i in range(1, len(keys)) if keys[i][0] == keys[i - 1][0] and keys[i][1] != keys[i - 1][1]}
    if loops and keys[-1][0] - keys[0][0] == sequence["duration"] and keys[-1][1] != keys[0][1]:
        found.add(0)
    return found


def timeline(tracks, warn, guests=()):
    """The world times to sample tracks at, in milliseconds, and whether they loop: from 0 to the
    period every looping track repeats in, or for tracks that don't all loop, until the last one's
    last change, held after. guests are tracks sampled along with them, which change neither
    whether they loop nor the period."""
    periods, ends, marks, steps = [], [0.0], set(), set()
    loops = True
    constant = set()
    for track in tracks:
        c, s = track["controller"], track["sequence"]
        if not s["valid_first"] <= s["valid_last"] < len(s["keys"]):
            warn("keyframe sequences' valid ranges that wrap or overrun taken as every key frame")
        if all(value == s["keys"][0][1] for _, value in s["keys"]) and c["active_start"] == c["active_end"]:
            constant.add(id(track))  # The same value always.
            continue
        bounded = c["active_start"] != c["active_end"]
        if bounded:
            loops = False
            ends.append(float(max(c["active_start"], c["active_end"])))
            steps.update((float(c["active_start"]), float(c["active_end"])))
        speed = c["speed"]
        if s["repeat"] == REPEAT_LOOP and s["duration"] > 0 and speed != 0.0:
            periods.append(s["duration"] / abs(speed))
        else:
            loops = loops and speed == 0.0
            if speed != 0.0:
                # When its sequence time passes its first and last key frames.
                for t in (s["keys"][0][0], s["keys"][-1][0]):
                    ends.append(c["reference_world_time"] + (t - c["reference_sequence_time"]) / speed)
    if loops and periods:
        period = periods[0]
        for p in periods[1:]:
            # The same period, as exporters round durations a millisecond either way; else the
            # least common multiple, in whole milliseconds, if it is short enough.
            if abs(p - period) <= 0.001 * max(p, period):
                period = max(period, p)
                continue
            a, b = int(round(period)), int(round(p))
            lcm = a * b // math.gcd(a, b) if a and b else max(a, b)
            if lcm > 4 * max(period, p) or lcm > MAX_ANIMATION_MS:
                warn("animations of different periods sampled over the longest, a seam where it loops")
                period = max(period, p)
            else:
                period = float(lcm)
        end = period
    else:
        end = max(ends + periods)
        if periods:
            warn("looping and holding animations together play once and hold")
        loops = False
    if guests:
        guest_times, guests_loop = timeline(guests, lambda message: None)
        guest_end = guest_times[-1]
        if not loops and not guests_loop:
            end = max(end, guest_end)
        elif guest_end > 0.0 and not (loops and guests_loop and abs(end / guest_end - round(end / guest_end)) <= 0.001 * end / guest_end):
            warn("animations of materials and textures cut to the length of the clip they play in")
        for track in guests:
            c = track["controller"]
            if c["active_start"] != c["active_end"]:
                steps.update((float(c["active_start"]), float(c["active_end"])))
        tracks = list(tracks) + list(guests)
    if end > MAX_ANIMATION_MS:
        warn("animations sampled over their first five minutes")
        end = MAX_ANIMATION_MS
    if end <= 0.0:
        return [0.0], False
    # Dense samples, every key frame, and just before the steps of step-interpolated sequences,
    # of values that jump and of active intervals: what the frames are picked from.
    samples = int(math.ceil(end / SAMPLE_MS))
    times = {k * end / samples for k in range(samples + 1)}
    for track in tracks:
        c, s = track["controller"], track["sequence"]
        speed = c["speed"]
        if speed == 0.0 or id(track) in constant:
            continue
        jumping = jumps(s)

        def world(sequence_time):
            return c["reference_world_time"] + (sequence_time - c["reference_sequence_time"]) / speed

        duration = s["duration"] if s["repeat"] == REPEAT_LOOP and s["duration"] > 0 else 0
        for i, (key_time, _) in enumerate(s["keys"]):
            into = steps if s["interpolation"] == INTERPOLATE_STEP or i in jumping else marks
            if not duration:
                into.add(world(key_time))
                continue
            # Its key frames' world times from 0 to end: key_time + cycle * duration.
            bounds = sorted(c["reference_sequence_time"] + (t - c["reference_world_time"]) * speed for t in (0.0, end))
            for cycle in range(int(math.floor((bounds[0] - key_time) / duration)), int(math.ceil((bounds[1] - key_time) / duration)) + 1):
                into.add(world(key_time + cycle * duration))
    for t in marks:
        if 0.0 <= t <= end:
            times.add(t)

    def not_before(t):
        # Frame times are in steps of 1 / FIXED_ONE seconds: rounded down, a jump's would still
        # have the value before it, and a loop's end the last value rather than the first.
        return math.ceil(t * FIXED_ONE / 1000.0 - SAME_TIME) * 1000.0 / FIXED_ONE

    for t in steps:
        if 0.0 <= t <= end:
            times.add(not_before(t))
        if 0.5 <= t <= end:
            times.add(t - 0.5)
    if loops:
        times = {t for t in times if t < end}
        times.add(not_before(end))
    # Frame times are kept in sr_fixed_t seconds: no two the same.
    out, seen = [], set()
    for t in sorted(times):
        k = fixed(t / 1000.0)
        if k not in seen:
            seen.add(k)
            out.append(k * 1000.0 / FIXED_ONE)
    return out, loops


def stepped(times, values):
    """Whether a channel's values change at jumps alone, held between them: from the sample just
    before each (timeline()) to the one at it, under a millisecond apart."""
    return all(a == b or after - before < 1.0 for before, after, a, b in zip(times, times[1:], values, values[1:]))


def keep_frames(count, reproduces):
    """The samples to keep as key frames, the first and the last among them: from each kept one,
    the farthest that a blend reaches, reproduces(a, b, k) saying whether a blend of samples a and
    b reproduces sample k between them. Found by doubling the span, then halving the gap between
    the last that reached and the first that didn't."""

    def spans(a, b):
        return all(reproduces(a, b, k) for k in range(a + 1, b))

    last = count - 1
    kept = [0]
    a = 0
    while a < last:
        good, step = a + 1, 1
        bad = None
        while good < last:
            b = min(a + 2 * step, last)
            if spans(a, b):
                good, step = b, step * 2
            else:
                bad = b
                break
        while bad is not None and bad - good > 1:
            middle = (good + bad) // 2
            if spans(a, middle):
                good = middle
            else:
                bad = middle
        kept.append(good)
        a = good
    return kept


MERGE_BUDGET = 0.25  # How much more key frame data merging animations may cost, as a share of the least.


def merge_animations(groups):
    """Nodes' animations merged, as each costs time every frame on the ESP32 (about 4.5 us, or 1.5
    for each after the first on a node): the
    two whose merge adds the fewest values first, a merged one keeping the key frames of both,
    while the values come to at most MERGE_BUDGET more than unmerged. In the corpus that halves
    the animators of the files with most. groups maps each kept frames' indices to the nodes'
    entries, (node, samples, channels); gives (kept frames' indices, entries) for each."""
    def values(entries):
        return sum(len(channel["values"][0]) for _, _, channels in entries for channel in channels)

    live = {}
    for kept, entries in groups.items():
        live[len(live)] = (set(kept), entries, values(entries))
    least = sum(len(kept) * size for kept, _, size in live.values())
    total = least
    heap = []

    def push(i, j):
        (a, _, va), (b, _, vb) = live[i], live[j]
        heapq.heappush(heap, (len(a | b) * (va + vb) - len(a) * va - len(b) * vb, i, j))

    keys = list(live)
    for x in range(len(keys)):
        for y in range(x + 1, len(keys)):
            push(keys[x], keys[y])
    after = len(live)
    while heap:
        extra, i, j = heapq.heappop(heap)
        if i not in live or j not in live:
            continue
        if total + extra > least * (1.0 + MERGE_BUDGET):
            break
        total += extra
        (a, ea, va), (b, eb, vb) = live.pop(i), live.pop(j)
        live[after] = (a | b, ea + eb, va + vb)
        for k in list(live):
            if k != after:
                push(k, after)
        after += 1
    # In the order of their first nodes, so that the output follows the tree.
    merged = [(sorted(kept), sorted(entries, key=lambda entry: entry[0])) for kept, entries, _ in live.values()]
    return sorted(merged, key=lambda group: group[1][0][0])


def ambient_lit(objects):
    """Whether the file has an ambient light that shines."""
    return any(o is not None and o["kind"] == LIGHT and o["mode"] == LIGHT_AMBIENT and o.get("rendering", 1)
               and o["intensity"] != 0 and any(o["color"]) for o in objects[1:])


# --- Scenes -----------------------------------------------------------------------------------

NODE_KINDS = (GROUP, WORLD, MESH, SKINNED_MESH, MORPHING_MESH, SPRITE3D, CAMERA, LIGHT)
QUATERNION_ONE = 1 << 30  # SR_3D_QUATERNION_ONE
FIXED_LIMIT = (2 ** 31 - 1) / FIXED_ONE  # The largest sr_fixed_t.


def assets_hash(name):
    """sr_assets_hash() of a name's bytes: the 32-bit FNV-1a hash."""
    h = 0x811c9dc5
    for b in name:
        h = ((h ^ b) * 0x01000193) & 0xffffffff
    return h


def name_table(objects):
    """The names of userIDs, from the header object's authoring string, as Swerve Author writes it:
    a line "<userID> <name>" each, between <SwerveAuthor2NameTable> and its end tag. The names are
    bytes, as they are hashed."""
    header = objects[1] if len(objects) > 1 and objects[1] is not None and objects[1]["kind"] == HEADER else None
    table = re.search(rb"<SwerveAuthor2NameTable>\r?\n(.*?)</SwerveAuthor2NameTable>", header.get("authoring", b"") if header else b"", re.S)
    names = {}
    for line in table.group(1).splitlines() if table else ():
        key, _, name = line.partition(b" ")
        if key.isdigit() and name:
            names[int(key)] = name.rstrip(b"\r")
    return names


def c_string(name):
    """A name's bytes as a C string literal: printable ASCII as it is, the rest in octal."""
    out = []
    for b in name:
        if b in (0x22, 0x5c):
            out.append("\\" + chr(b))
        elif 0x20 <= b < 0x7f:
            out.append(chr(b))
        else:
            out.append(f"\\{b:03o}")
    return '"' + "".join(out) + '"'


def matrix_quaternion(r):
    """A 3x3 rotation, row-major, as a unit quaternion (x, y, z, w), w not negative."""
    trace = r[0] + r[4] + r[8]
    if trace > 0:
        k = math.sqrt(trace + 1.0) * 2
        q = ((r[7] - r[5]) / k, (r[2] - r[6]) / k, (r[3] - r[1]) / k, k / 4)
    elif r[0] > r[4] and r[0] > r[8]:
        k = math.sqrt(1.0 + r[0] - r[4] - r[8]) * 2
        q = (k / 4, (r[1] + r[3]) / k, (r[2] + r[6]) / k, (r[7] - r[5]) / k)
    elif r[4] > r[8]:
        k = math.sqrt(1.0 + r[4] - r[0] - r[8]) * 2
        q = ((r[1] + r[3]) / k, k / 4, (r[5] + r[7]) / k, (r[2] - r[6]) / k)
    else:
        k = math.sqrt(1.0 + r[8] - r[0] - r[4]) * 2
        q = ((r[2] + r[6]) / k, (r[5] + r[7]) / k, k / 4, (r[3] - r[1]) / k)
    length = math.sqrt(sum(c * c for c in q))
    q = tuple(c / length for c in q)
    return tuple(-c for c in q) if q[3] < 0 else q


def determinant3(a):
    return (a[0] * (a[4] * a[8] - a[5] * a[7]) - a[1] * (a[3] * a[8] - a[5] * a[6]) + a[2] * (a[3] * a[7] - a[4] * a[6]))


def svd3(a):
    """A 3x3 matrix, row-major, as U, s, V with a = U diag(s) V^T: U and V rotations, row-major, and
    s the scales, the last negative where a mirrors. From the eigenvectors of a^T a (Jacobi)."""
    b = [sum(a[k * 3 + i] * a[k * 3 + j] for k in range(3)) for i in range(3) for j in range(3)]
    v = [1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0]
    for _ in range(50):
        off = abs(b[1]) + abs(b[2]) + abs(b[5])
        if off < 1e-30 * max(1e-300, b[0] + b[4] + b[8]):
            break
        for p, q in ((0, 1), (0, 2), (1, 2)):
            if b[p * 3 + q] == 0.0:
                continue
            theta = (b[q * 3 + q] - b[p * 3 + p]) / (2.0 * b[p * 3 + q])
            t = (1.0 if theta >= 0 else -1.0) / (abs(theta) + math.sqrt(theta * theta + 1.0))
            c = 1.0 / math.sqrt(t * t + 1.0)
            s = t * c
            # b = J^T b J, v = v J, J the rotation in the plane of p and q.
            for k in range(3):
                bkp, bkq = b[k * 3 + p], b[k * 3 + q]
                b[k * 3 + p], b[k * 3 + q] = c * bkp - s * bkq, s * bkp + c * bkq
            for k in range(3):
                bpk, bqk = b[p * 3 + k], b[q * 3 + k]
                b[p * 3 + k], b[q * 3 + k] = c * bpk - s * bqk, s * bpk + c * bqk
            for k in range(3):
                vkp, vkq = v[k * 3 + p], v[k * 3 + q]
                v[k * 3 + p], v[k * 3 + q] = c * vkp - s * vkq, s * vkp + c * vkq
    order = sorted(range(3), key=lambda i: -b[i * 3 + i])
    v = [v[r * 3 + order[c]] for r in range(3) for c in range(3)]
    sigma = [math.sqrt(max(b[i * 3 + i], 0.0)) for i in order]
    if determinant3(v) < 0:
        for r in range(3):
            v[r * 3 + 2] = -v[r * 3 + 2]
    # U's columns: a v_i / s_i, the last the cross product of the first two, so that U is a
    # rotation, and s's last takes a's mirroring.
    u = [0.0] * 9
    for c in range(2):
        col = [sum(a[r * 3 + k] * v[k * 3 + c] for k in range(3)) for r in range(3)]
        length = math.sqrt(sum(x * x for x in col))
        if length < 1e-30:
            col, length = [1.0 if r == c else 0.0 for r in range(3)], 1.0
        for r in range(3):
            u[r * 3 + c] = col[r] / length
    # Gram-Schmidt the second against the first, for a singular a.
    dot = sum(u[r * 3] * u[r * 3 + 1] for r in range(3))
    col = [u[r * 3 + 1] - dot * u[r * 3] for r in range(3)]
    length = math.sqrt(sum(x * x for x in col)) or 1.0
    for r in range(3):
        u[r * 3 + 1] = col[r] / length
    cross = (u[3] * u[7] - u[6] * u[4], u[6] * u[1] - u[0] * u[7], u[0] * u[4] - u[3] * u[1])
    for r in range(3):
        u[r * 3 + 2] = cross[r]
    third = [sum(a[r * 3 + k] * v[k * 3 + 2] for k in range(3)) for r in range(3)]
    sigma[2] = sum(third[r] * u[r * 3 + 2] for r in range(3))
    return u, sigma, v


def placements(m):
    """An affine transform as placements, each (translation, rotation, scale): one, its rotation
    from m's columns, where they are at right angles; else two, U s and then V^T of m's singular
    value decomposition, as no one placement holds a shear. The rotation is 3x3, row-major."""
    a = [m[r * 4 + c] for r in range(3) for c in range(3)]
    t = (m[3], m[7], m[11])
    lengths = [math.sqrt(sum(a[r * 3 + c] ** 2 for r in range(3))) for c in range(3)]
    largest = max(lengths)
    kept = [c for c in range(3) if lengths[c] > 1e-9 * largest] if largest > 0 else []
    cosines = [abs(sum(a[r * 3 + i] * a[r * 3 + j] for r in range(3))) / (lengths[i] * lengths[j]) for i in kept for j in kept if i < j]
    if max(cosines, default=0.0) < 1e-5:
        # A scale of 0 along an axis leaves its column 0: the rotation's is made from the others.
        columns = [[a[r * 3 + c] / lengths[c] for r in range(3)] if c in kept else None for c in range(3)]
        mirrored = len(kept) == 3 and determinant3(a) < 0
        if len(kept) < 3:
            lengths = [lengths[c] if c in kept else 0.0 for c in range(3)]
            if not kept:
                columns = [[1.0, 0.0, 0.0], [0.0, 1.0, 0.0], None]
            elif len(kept) == 1:
                k = kept[0]
                x = columns[k]
                other = [0.0, 0.0, 1.0] if abs(x[2]) < 0.9 else [1.0, 0.0, 0.0]
                y = [x[1] * other[2] - x[2] * other[1], x[2] * other[0] - x[0] * other[2], x[0] * other[1] - x[1] * other[0]]
                n = math.sqrt(sum(v * v for v in y))
                columns[(k + 1) % 3] = [v / n for v in y]
            missing = next(c for c in range(3) if columns[c] is None)
            u, v = columns[(missing + 1) % 3], columns[(missing + 2) % 3]
            columns[missing] = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
        if mirrored:
            lengths[2] = -lengths[2]
            columns[2] = [-v for v in columns[2]]
        r = [columns[c][i] for i in range(3) for c in range(3)]
        return [(t, r, tuple(lengths))]
    u, sigma, v = svd3(a)
    v_transposed = [v[c * 3 + r] for r in range(3) for c in range(3)]
    return [(t, u, tuple(sigma)), ((0.0, 0.0, 0.0), v_transposed, (1.0, 1.0, 1.0))]


def node_light_type(mode):
    return {LIGHT_AMBIENT: "SR_3D_NODE_LIGHT_AMBIENT", LIGHT_DIRECTIONAL: "SR_3D_NODE_LIGHT_DIRECTIONAL",
            LIGHT_OMNI: "SR_3D_NODE_LIGHT_OMNI", LIGHT_SPOT: "SR_3D_NODE_LIGHT_SPOT"}.get(mode)


# --- Conversion -----------------------------------------------------------------------------

def identifier(name):
    name = re.sub(r"[^0-9A-Za-z]", "_", name).lower()
    return "m" + name if name[:1].isdigit() else name


def layer(appearance):
    """An Appearance's layer, -63 to 63, as sr_3d_material_t and sr_3d_sprite_t take it."""
    return appearance["layer"] - 256 if appearance["layer"] >= 128 else appearance["layer"]


def fixed(value):
    """sr_fixed_t of a float, rounded to nearest."""
    return int(math.floor(value * FIXED_ONE + 0.5))


def fixed_text(k):
    """k / 4096 as SR_FLOAT_TO_FIXED gives back exactly."""
    return f"SR_FLOAT_TO_FIXED({repr(k / FIXED_ONE)})"


def transform_point(m, p):
    return [m[r * 4] * p[0] + m[r * 4 + 1] * p[1] + m[r * 4 + 2] * p[2] + m[r * 4 + 3] for r in range(3)]


def normal_matrix(m):
    """The inverse transpose of m's upper 3x3, row-major, or None if it's singular."""
    a, b, c, d, e, f, g, h, i = m[0], m[1], m[2], m[4], m[5], m[6], m[8], m[9], m[10]
    det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g)
    if abs(det) < 1e-12:
        return None, 0.0
    # The cofactor matrix is the inverse transpose times det; its sign doesn't matter once normalised.
    cof = [e * i - f * h, -(d * i - f * g), d * h - e * g,
           -(b * i - c * h), a * i - c * g, -(a * h - b * g),
           b * f - c * e, -(a * f - c * d), a * e - b * d]
    return [v / det for v in cof], det


def invert(m):
    """The inverse of an affine 4x4 transform, or None if it's singular."""
    cofactors, det = normal_matrix(m)
    if cofactors is None:
        return None
    # normal_matrix gives the inverse's transpose.
    linear = [cofactors[c * 3 + r] for r in range(3) for c in range(3)]
    t = [-sum(linear[r * 3 + k] * m[k * 4 + 3] for k in range(3)) for r in range(3)]
    return linear[0:3] + [t[0]] + linear[3:6] + [t[1]] + linear[6:9] + [t[2]] + [0.0, 0.0, 0.0, 1.0]


def decompose(m):
    """A bone's transform as sr_3d keeps it, a unit quaternion (x, y, z, w), a translation and a
    uniform scale, the scale applying first; and how far m's linear part is from that, relative
    to its scale, or -1 for a mirroring, which it can't keep."""
    linear = [m[r * 4 + c] for r in range(3) for c in range(3)]
    t = (m[3], m[7], m[11])
    det = (linear[0] * (linear[4] * linear[8] - linear[5] * linear[7]) - linear[1] * (linear[3] * linear[8] - linear[5] * linear[6])
           + linear[2] * (linear[3] * linear[7] - linear[4] * linear[6]))
    if abs(det) < 1e-15:
        return (0.0, 0.0, 0.0, 1.0), t, 0.0, 0.0
    s = abs(det) ** (1.0 / 3.0)
    r = [v / s * (1.0 if det > 0 else -1.0) for v in linear]
    # The nearest rotation: the polar decomposition's, by averaging with the inverse transpose.
    for _ in range(30):
        previous = r
        cof = [r[4] * r[8] - r[5] * r[7], -(r[3] * r[8] - r[5] * r[6]), r[3] * r[7] - r[4] * r[6],
               -(r[1] * r[8] - r[2] * r[7]), r[0] * r[8] - r[2] * r[6], -(r[0] * r[7] - r[1] * r[6]),
               r[1] * r[5] - r[2] * r[4], -(r[0] * r[5] - r[2] * r[3]), r[0] * r[4] - r[1] * r[3]]
        d = r[0] * cof[0] + r[1] * cof[1] + r[2] * cof[2]
        r = [(r[k] + cof[k] / d) / 2.0 for k in range(9)]
        if max(abs(r[k] - previous[k]) for k in range(9)) < 1e-12:
            break
    trace = r[0] + r[4] + r[8]
    if trace > 0:
        k = math.sqrt(trace + 1.0) * 2
        q = ((r[7] - r[5]) / k, (r[2] - r[6]) / k, (r[3] - r[1]) / k, k / 4)
    elif r[0] > r[4] and r[0] > r[8]:
        k = math.sqrt(1.0 + r[0] - r[4] - r[8]) * 2
        q = (k / 4, (r[1] + r[3]) / k, (r[2] + r[6]) / k, (r[7] - r[5]) / k)
    elif r[4] > r[8]:
        k = math.sqrt(1.0 + r[4] - r[0] - r[8]) * 2
        q = ((r[1] + r[3]) / k, k / 4, (r[5] + r[7]) / k, (r[2] - r[6]) / k)
    else:
        k = math.sqrt(1.0 + r[8] - r[0] - r[4]) * 2
        q = ((r[2] + r[6]) / k, (r[5] + r[7]) / k, k / 4, (r[3] - r[1]) / k)
    length = math.sqrt(sum(c * c for c in q))
    q = tuple(c / length for c in q)
    if det < 0:
        return q, t, s, -1.0
    error = max(abs(linear[k] - s * r[k]) for k in range(9)) / s
    return q, t, s, error


def bone_matrix(bone):
    """A bone's (rotation, translation, scale) as a transform: rotation * (scale * p) + translation."""
    q, t, s = bone
    m = quaternion_matrix(q)
    return [s * m[0], s * m[1], s * m[2], t[0], s * m[4], s * m[5], s * m[6], t[1], s * m[8], s * m[9], s * m[10], t[2]]


def apply_matrix(m, p):
    x, y, z = p
    return (m[0] * x + m[1] * y + m[2] * z + m[3], m[4] * x + m[5] * y + m[6] * z + m[7], m[8] * x + m[9] * y + m[10] * z + m[11])


def apply_bone(bone, p):
    """A point posed by a bone's (rotation, translation, scale)."""
    return apply_matrix(bone_matrix(bone), p)


def blend_bone(a, b, f):
    """Two bones' transforms blended as sr_3d blends key frames: the rotation the short way round,
    the translation and scale linearly."""
    qa, qb = a[0], b[0]
    if sum(qa[k] * qb[k] for k in range(4)) < 0:
        qb = tuple(-c for c in qb)
    q = [qa[k] + (qb[k] - qa[k]) * f for k in range(4)]
    length = math.sqrt(sum(c * c for c in q)) or 1.0
    return (tuple(c / length for c in q), tuple(a[1][k] + (b[1][k] - a[1][k]) * f for k in range(3)), a[2] + (b[2] - a[2]) * f)


def distance(p, q):
    return math.sqrt(sum((p[a] - q[a]) ** 2 for a in range(3)))


def quantise_bone(bone, step):
    """A bone's transform as an sr_3d_skin_t key frame keeps it: the rotation's x, y, z, w in
    1.14, the translation in the positions' steps and the scale in 3.12, at least the smallest."""
    q, t, s = bone
    if q[3] < 0:
        q = tuple(-c for c in q)
    rotation = [max(-16384, min(16384, int(round(c * 16384.0)))) for c in q]
    translation = [max(-32768, min(32767, int(round(c / step)))) for c in t]
    return rotation + translation + [max(1, min(32767, int(round(s * FIXED_ONE))))]


def dequantise_bone(key, step):
    return (tuple(c / 16384.0 for c in key[:4]), tuple(c * step for c in key[4:7]), key[7] / FIXED_ONE)


def store_positions(points, reach=0.0):
    """As MeshExporter.cs's StorePositions: the smallest power-of-two range, a centre on its steps.
    reach is how far a skin's translations go, which the steps must reach in 16 bits too."""
    lo = [min(p[a] for p in points) for a in range(3)]
    hi = [max(p[a] for p in points) for a in range(3)]
    for n in range(-16, 16):
        step = 2.0 ** (n - 15)
        grid = max(step, 1.0 / FIXED_ONE)
        center = [round((lo[a] + hi[a]) / 2.0 / grid) * grid for a in range(3)]
        if reach > 32767 * step:
            continue
        if all(hi[a] - center[a] <= 32767 * step and center[a] - lo[a] <= 32768 * step for a in range(3)):
            values = [[int(math.floor((p[a] - center[a]) / step + 0.5)) for a in range(3)] for p in points]
            extents = [max(int(math.ceil(abs(v[a] * step * FIXED_ONE))) for v in values) for a in range(3)]
            return n, [int(round(c * FIXED_ONE)) for c in center], values, extents
    raise ReachError("a mesh reaches too far for 16-bit positions: try --scale")


def quantise_colors(colors):
    """A palette of at most 256 colours for a list of (r, g, b, a), and each colour's index in it."""
    for bits in range(8, 0, -1):
        mask = (0xff << (8 - bits)) & 0xff
        buckets = {}
        keys = []
        for c in colors:
            key = (c[0] & mask, c[1] & mask, c[2] & mask)
            buckets.setdefault(key, []).append(c)
            keys.append(key)
        if len(buckets) <= 256:
            order = {}
            palette = []
            for key, members in buckets.items():
                order[key] = len(palette)
                palette.append(tuple(int(round(sum(m[ch] for m in members) / len(members))) for ch in range(4)))
            return palette, [order[k] for k in keys], bits < 8
    raise M3GError("unreachable")


# --- Textures ---------------------------------------------------------------------------------

def texture_kind(alphas, threshold, blends):
    """What a texture becomes: "opaque", "keyed" or "alpha", by its texels' alphas (empty for an
    image without alpha), M3G's alpha threshold (0 for none) and whether its appearance blends
    (BLEND_ALPHA or BLEND_ALPHA_ADD). A texel under the threshold is cut out, as M3G's alpha test
    does. A blending appearance's graded alpha makes an alpha pixmap, its 0 and 255 alone a key,
    which draws without reading what is behind; one that doesn't blend has only the alpha test,
    a key."""
    cut = [0 if threshold and a < threshold else a for a in alphas]
    if all(a == 255 for a in cut):
        return "opaque"
    if blends:
        return "keyed" if all(a in (0, 255) for a in cut) else "alpha"
    return "keyed" if threshold else "opaque"


def expand565(q, bits):
    """A 5- or 6-bit channel widened to 8 bits as sr_assets.h widens it: its top bits repeated."""
    return (q << (8 - bits)) | (q >> (2 * bits - 8))


def diffuse565(texels, w, h):
    """Premultiplied (r, g, b, a) texels as 565 values, each channel error-diffused (Floyd-Steinberg)
    so that an area keeps its 8-bit colour on average. A texel of alpha 0 stays black and takes no
    error, as it is never drawn."""
    error = [[0.0, 0.0, 0.0] for _ in range(w * h)]
    out = [0] * (w * h)
    for y in range(h):
        for x in range(w):
            i = y * w + x
            if texels[i][3] == 0:
                continue
            q = []
            for c, bits in enumerate((5, 6, 5)):
                v = min(max(texels[i][c] + error[i][c], 0.0), 255.0)
                top = (1 << bits) - 1
                k = min(top, int(v * top / 255.0 + 0.5))
                # The nearest of k and its neighbours, as they widen.
                k = min((j for j in (k - 1, k, k + 1) if 0 <= j <= top), key=lambda j: abs(expand565(j, bits) - v))
                q.append(k)
                e = v - expand565(k, bits)
                for dx, dy, share in ((1, 0, 7), (-1, 1, 3), (0, 1, 5), (1, 1, 1)):
                    if 0 <= x + dx < w and y + dy < h:
                        error[(y + dy) * w + x + dx][c] += e * share / 16.0
            out[i] = (q[0] << 11) | (q[1] << 5) | q[2]
    return out


def alpha_pixmap_text(name, w, h, texels):
    """An alpha pixmap's C (sr_backbuffer_type_alpha) of straight (r, g, b, a) texels: each colour
    premultiplied by its alpha, rounded as sr_alpha_texel() rounds it, then for 565 builds
    error-diffused, which keeps a faint texel's colour on average."""
    premultiplied = [tuple((c * a + 127) // 255 for c in (r, g, b)) + (a,) for r, g, b, a in texels]
    xrgb = [(a << 24) | (r << 16) | (g << 8) | b for r, g, b, a in premultiplied]
    rgb565 = diffuse565(premultiplied, w, h)
    plain = [(t[3] << 16) | p for t, p in zip(premultiplied, rgb565)]
    swapped = [(t[3] << 16) | ((p & 0xff) << 8) | (p >> 8) for t, p in zip(premultiplied, rgb565)]
    lines = [f"static const sr_alpha_texel_t {name}_texels[] PROGMEM = {{"]
    for condition, values, digits in (("#if defined(SR_PIXEL_XRGB8888)", xrgb, 8),
                                      ("#elif defined(SR_PIXEL_RGB565)", plain, 6),
                                      ("#else // SR_PIXEL_RGB565_SWAPPED", swapped, 6)):
        lines.append(condition)
        lines += ["    " + ", ".join(f"0x{p:0{digits}x}" for p in values[y * w:(y + 1) * w]) + "," for y in range(h)]
    lines += ["#endif", "};"]
    lines += [
        f"static const sr_backbuffer_t {name} PROGMEM = {{",
        f"    .buffer = (uint8_t*){name}_texels,",
        f"    .width = {w},",
        f"    .height = {h},",
        f"    .pitch = {w} * sizeof(*{name}_texels),",
        "    .scissor_x0 = 0,",
        "    .scissor_y0 = 0,",
        f"    .scissor_x1 = {w - 1},",
        f"    .scissor_y1 = {h - 1},",
        "    .type = (sr_backbuffer_type_t)(sr_backbuffer_type_pixmap | sr_backbuffer_type_alpha | sr_backbuffer_type_external),",
        "};",
    ]
    return "\n".join(lines)


class Converter:
    def __init__(self, path, warn):
        self.path = path
        self.name = identifier(os.path.splitext(os.path.basename(path))[0])
        self.warn = warn
        self.objects = read_m3g(path, warn)
        LOCAL_TRANSFORMS.clear()
        self.ambient_lit = ambient_lit(self.objects)
        self.textures = {}   # (id(image), threshold, tint, blends) -> (C name, width, height, kind)
        self.texture_text = []
        self.materials = {}  # key -> C name
        self.material_text = []
        self.mesh_text = []
        self.mesh_names = []
        self.crops = {}      # (id(image), crop, alpha factor, keyed) -> the crop as an image of its own
        self.sheets = {}     # its fields -> C name
        self.sheet_text = []
        self.sprites = {}    # its fields -> C name
        self.sprite_text = []
        self.sprite_names = []
        self.scene = False   # Whether nodes place meshes and carry alpha factors, rather than a flattened scene.
        self.surface_group = {}    # id(Material or Texture2D) -> its clip group's index, in a scene.
        self.surface_samples = {}  # id(Material or Texture2D) -> its animated values at each time of its group's clips.
        self.texture_motions = {}  # id(Texture2D) -> texture_motion()

    # Textures.

    def image_rgba(self, image):
        """An Image2D's pixels as (r, g, b, a) tuples, top row first."""
        fmt, w, h = image["format"], image["width"], image["height"]
        size = {IMAGE_ALPHA: 1, IMAGE_LUMINANCE: 1, IMAGE_LUMINANCE_ALPHA: 2, IMAGE_RGB: 3, IMAGE_RGBA: 4}[fmt]
        palette, pixels = image["palette"], image["pixels"]
        if palette:
            entries = [palette[i:i + size] for i in range(0, len(palette), size)]
            texels = [entries[p] if p < len(entries) else bytes(size) for p in pixels[:w * h]]
        else:
            texels = [pixels[i * size:(i + 1) * size] for i in range(w * h)]
        out = []
        for t in texels:
            if fmt == IMAGE_ALPHA:
                out.append((255, 255, 255, t[0]))
            elif fmt == IMAGE_LUMINANCE:
                out.append((t[0], t[0], t[0], 255))
            elif fmt == IMAGE_LUMINANCE_ALPHA:
                out.append((t[0], t[0], t[0], t[1]))
            elif fmt == IMAGE_RGB:
                out.append((t[0], t[1], t[2], 255))
            else:
                out.append(tuple(t))
        return out

    def texture(self, image, threshold, tint, blends):
        """A texture's C name, size and kind: the image times tint, its alpha under threshold (0 for
        none) cut out, an opaque, keyed or alpha pixmap as texture_kind() picks."""
        key = (id(image), threshold, tint, blends)
        if key in self.textures:
            return self.textures[key]
        name = f"{self.name}_texture{len(self.textures)}"
        w, h = image["width"], image["height"]
        texels = self.image_rgba(image)
        if tint != (255, 255, 255):
            texels = [((r * tint[0] + 127) // 255, (g * tint[1] + 127) // 255, (b * tint[2] + 127) // 255, a) for r, g, b, a in texels]
        has_alpha = image["format"] in (IMAGE_ALPHA, IMAGE_LUMINANCE_ALPHA, IMAGE_RGBA)
        kind = texture_kind([a for _, _, _, a in texels] if has_alpha else [], threshold, blends)
        if kind == "alpha":
            self.texture_text.append(alpha_pixmap_text(name, w, h, [(r, g, b, 0 if threshold and a < threshold else a) for r, g, b, a in texels]))
            self.textures[key] = (name, w, h, kind)
            return self.textures[key]
        # Keyed below the threshold, or below 128 for a blending appearance's 0 and 255 alone.
        threshold = (threshold or 128) if kind == "keyed" else 0
        keyed = False
        # The texels as sr_pixel() makes them in each pixel format, written out: a macro a texel
        # runs clang out of source locations in the largest files.
        xrgb, rgb565 = [], []
        for r, g, b, a in texels:
            if threshold and a < threshold:
                keyed = True
                r, g, b = 255, 0, 255  # SR_PIXEL_MAGENTA, the key.
            elif threshold and (r >> 3, g >> 2, b >> 3) == (31, 0, 31):
                g = 4  # Keeps an opaque texel off the key.
            xrgb.append((r << 16) | (g << 8) | b)
            rgb565.append(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
        swapped = [((p & 0xff) << 8) | (p >> 8) for p in rgb565]
        lines = [f"static const sr_pixel_t {name}_pixmap[] PROGMEM = {{"]
        for condition, values, digits in (("#if defined(SR_PIXEL_XRGB8888)", xrgb, 6),
                                          ("#elif defined(SR_PIXEL_RGB565)", rgb565, 4),
                                          ("#else // SR_PIXEL_RGB565_SWAPPED", swapped, 4)):
            lines.append(condition)
            lines += ["    " + ", ".join(f"0x{p:0{digits}x}" for p in values[y * w:(y + 1) * w]) + "," for y in range(h)]
        lines += ["#endif", "};"]
        kind = "sr_backbuffer_type_pixmap | sr_backbuffer_type_external" + (" | sr_backbuffer_type_keyed" if keyed else "")
        lines += [
            f"static const sr_backbuffer_t {name} PROGMEM = {{",
            f"    .buffer = (uint8_t*){name}_pixmap,",
            f"    .width = {w},",
            f"    .height = {h},",
            f"    .pitch = {w} * sizeof(*{name}_pixmap),",
            "    .scissor_x0 = 0,",
            "    .scissor_y0 = 0,",
            f"    .scissor_x1 = {w - 1},",
            f"    .scissor_y1 = {h - 1},",
            f"    .type = (sr_backbuffer_type_t)({kind}),",
        ]
        if keyed:
            lines.append("    .key = SR_PIXEL_MAGENTA,")
        lines.append("};")
        self.texture_text.append("\n".join(lines))
        self.textures[key] = (name, w, h, "keyed" if keyed else "opaque")
        return self.textures[key]

    # Materials.

    def samples_of(self, surface, objects):
        """An animated Material's or Texture2D's values, {property: value}, at each time of each of
        its clip group's clips, one clip after another; or None if nothing animates it."""
        group = self.surface_group.get(id(surface))
        if group is None:
            return None
        if id(surface) not in self.surface_samples:
            samples = []
            for _, muted, times, _ in self.clip_groups[group]:
                sample_clip(muted)
                samples += [animated(surface, objects, time, None) for time in times]
            sample_clip(())
            self.surface_samples[id(surface)] = samples
        return self.surface_samples[id(surface)]

    def material_values(self, material, objects):
        """A Material's colours, alpha (each from 0 to 1) and shininess at each time of its clips,
        {property: [values]}, those no track drives as stored; one of each if nothing animates it."""
        stored = {PROPERTY_DIFFUSE_COLOR: [c / 255.0 for c in material["diffuse"][:3]], PROPERTY_ALPHA: [material["diffuse"][3] / 255.0],
                  PROPERTY_EMISSIVE_COLOR: [c / 255.0 for c in material["emissive"]], PROPERTY_SPECULAR_COLOR: [c / 255.0 for c in material["specular"]],
                  PROPERTY_SHININESS: [material["shininess"]]}
        samples = self.samples_of(material, objects) or [{}]
        return {p: [[min(max(c, 0.0), 128.0 if p == PROPERTY_SHININESS else 1.0) for c in sample.get(p, value)] for sample in samples]
                for p, value in stored.items()}

    def texture_motion(self, texture, objects):
        """An animated Texture2D's transform T R S M apart: (what is left to bake into the texture
        coordinates or None, its scales and its translations at each time of its clips); or None if
        nothing animates it, or if it turns, which a material's scale and offset can't do."""
        if id(texture) in self.texture_motions:
            return self.texture_motions[id(texture)]
        motion = None
        samples = self.samples_of(texture, objects)
        if samples is not None:
            turns = [tuple(sample[PROPERTY_ORIENTATION]) if PROPERTY_ORIENTATION in sample else None for sample in samples]
            scales = [tuple(sample.get(PROPERTY_SCALE, texture["scale"])) for sample in samples]
            scales = [(s[0], s[0]) if len(s) == 1 else s[:2] for s in scales]
            translations = [tuple(sample.get(PROPERTY_TRANSLATION, texture["translation"]))[:2] for sample in samples]
            turn = identity()
            if turns[0] is not None:
                turn = quaternion_matrix(turns[0])
            elif texture["orientation"] is not None:
                turn = rotation(*texture["orientation"])
            if any(t != turns[0] for t in turns):
                self.warn("animation of textures that turn dropped: their transforms as stored")
            elif any(s != scales[0] for s in scales) and turn != identity() and any(s[0] != s[1] for s in scales):
                self.warn("animation of turned textures' scales, unless uniform, dropped: their transforms as stored")
            else:
                baked = turn
                if all(s == scales[0] for s in scales):
                    # One that doesn't change is baked too.
                    z = samples[0].get(PROPERTY_SCALE, texture["scale"])
                    scale = identity()
                    scale[0], scale[5], scale[10] = scales[0][0], scales[0][1], z[2] if len(z) > 2 else z[0]
                    baked = multiply(turn, scale)
                    scales = [(1.0, 1.0)] * len(scales)
                if texture["matrix"] is not None:
                    baked = multiply(baked, texture["matrix"])
                motion = (baked if baked != identity() else None, scales, translations)
        self.texture_motions[id(texture)] = motion
        return motion

    def compositing(self, compositing):
        """A CompositingMode (or None) as sr_3d takes it: its blending, the alpha threshold a
        texture's alpha is keyed at (0 for none), whether it blends (BLEND_ALPHA or
        BLEND_ALPHA_ADD), and its compositing flags. Modulate blending is drawn opaque, a texture's
        alpha keyed at the threshold or 128."""
        if compositing is None:
            return BLEND_REPLACE, 0, False, []
        blending, threshold = compositing["blending"], compositing["alpha_threshold"]
        if blending in (BLEND_MODULATE, BLEND_MODULATE_X2):
            self.warn("modulate blending drawn opaque, a texture's alpha keyed")
            threshold = threshold or 128
        flags = []
        if not compositing["depth_test"]:
            flags.append("SR_3D_DEPTH_TEST_OFF")
        if not compositing["depth_write"]:
            flags.append("SR_3D_DEPTH_WRITE_OFF")
        if not compositing["color_write"]:
            flags.append("SR_3D_COLOR_WRITE_OFF")
        if blending == BLEND_ALPHA_ADD:
            flags.append("SR_3D_BLEND_ADD")
        return blending, threshold, blending in (BLEND_ALPHA, BLEND_ALPHA_ADD), flags

    def material(self, objects, appearance, textured, vertex_colored, vertex_alpha=255, alpha_factor=1.0):
        """A submesh's material: (C name or None to skip, mesh colour mode, its texture's size or None,
        whether it blends).

        The mode says what colours the submesh's triangles: "vertex" for the mesh's vertex or default
        colours, or an (r, g, b) a lit material's triangles take in their place. vertex_alpha is the
        alpha the vertex or default colours share, or None where it varies; alpha_factor the node's
        alpha factor, its ancestors' included, from 0 to 1.
        """
        if appearance is None:
            return None, "vertex", None, False
        compositing = get(objects, appearance["compositing_mode"])
        polygon = get(objects, appearance["polygon_mode"])
        material = get(objects, appearance["material"])
        texture = None
        if appearance["textures"]:
            texture = get(objects, appearance["textures"][0])
            if len(appearance["textures"]) > 1:
                self.warn("texture units after the first dropped")
            if texture is not None and (get(objects, texture["image"]) is None or get(objects, texture["image"]).get("pixels") is None):
                self.warn("a texture without a readable image dropped")
                texture = None
            if texture is not None and not textured:
                self.warn("a texture on a mesh without texture coordinates dropped")
                texture = None
        if get(objects, appearance["fog"]) is not None and not self.scene:
            self.warn("fog dropped")

        blending, threshold, blends, flags = self.compositing(compositing)
        offset = (fixed(compositing["depth_offset_factor"]), fixed(compositing["depth_offset_units"])) if compositing else (0, 0)

        culling = polygon["culling"] if polygon else CULL_BACK
        flat = polygon is not None and polygon["shading"] == SHADE_FLAT
        perspective = bool(polygon and polygon["perspective_correction"])

        blend = "SR_3D_TEXTURE_MODULATE"
        if texture is not None:
            function = texture["blending"]
            if function == FUNC_REPLACE:
                blend = "SR_3D_TEXTURE_REPLACE"
            elif function != FUNC_MODULATE:
                self.warn("the decal, blend and add texture functions drawn as modulate")

        # Lighting: colour = (emissive + (ambient light + N.L * light) * diffuse) * mesh colour (*
        # texel), where M3G's is emissive + ambient * ambient light + N.L * diffuse * light, and its
        # vertex colours take the place of ambient and diffuse only with colour tracking. An animated
        # Material's are its values as its first clip starts, and what changes is its channels.
        tint = (255, 255, 255)
        channels = []

        def channel(name, values, tolerance=COLOR_TOLERANCE):
            channels.append({"property": "SR_3D_NODE_CHANNEL_" + name, "values": [tuple(fixed(c) for c in v) for v in values], "tolerance": tolerance * FIXED_ONE})

        if material is None:
            # Unlit: the vertex colour, times the texel. sr_3d lights a textured material, so the
            # texel replaces the colour instead: exact for white, or a default colour baked in.
            emissive, diffuse, specular, shininess = (1.0, 1.0, 1.0), (0.0, 0.0, 0.0), (0.0, 0.0, 0.0), 0.0
            mode = "vertex"
            if texture is not None and blend == "SR_3D_TEXTURE_MODULATE":
                blend = "SR_3D_TEXTURE_REPLACE"
                if vertex_colored == "vertex":
                    self.warn("unlit vertex colours on a texture dropped")
                elif vertex_colored != (255, 255, 255):
                    tint = vertex_colored
        else:
            values = self.material_values(material, objects)
            m_diffuse = values[PROPERTY_DIFFUSE_COLOR][0]
            emissives = values[PROPERTY_EMISSIVE_COLOR]
            specular = tuple(values[PROPERTY_SPECULAR_COLOR][0])
            shininess = values[PROPERTY_SHININESS][0][0]
            if material["tracking"]:
                diffuse, mode = (1.0, 1.0, 1.0), "vertex"
            elif texture is None:
                diffuse, mode = tuple(m_diffuse), (255, 255, 255)
                channel("DIFFUSE", values[PROPERTY_DIFFUSE_COLOR])
            else:
                # A textured material's diffuse is white: the mesh colour carries M3G's diffuse.
                emissives = [[e[c] / m_diffuse[c] if m_diffuse[c] > 0 else 0.0 for c in range(3)] for e in emissives]
                diffuse, mode = (1.0, 1.0, 1.0), tuple(int(round(c * 255.0)) for c in m_diffuse)
                if any(v != m_diffuse for v in values[PROPERTY_DIFFUSE_COLOR]):
                    self.warn("animation of textured materials' diffuse colour dropped: it is the mesh's colour")
            emissives = [tuple(min(c, 8.0) for c in e) for e in emissives]
            emissive = emissives[0]
            channel("EMISSIVE", emissives)
            channel("SPECULAR", values[PROPERTY_SPECULAR_COLOR])
            channel("SHININESS", values[PROPERTY_SHININESS], 0.5)
            if self.ambient_lit and not material["tracking"] and tuple(material["ambient"]) != tuple(material["diffuse"][:3]):
                self.warn("ambient colours other than the diffuse dropped: the ambient light takes the diffuse")

        # The fragment's alpha before texturing, constant over the submesh: a lit material's
        # diffuse alpha, or else the vertex or default colours'. Vertex colours' alpha that varies
        # is left out. A replacing texture with an alpha of its own replaces it.
        constants = [vertex_alpha]
        if material is not None and not material["tracking"]:
            constants = [v[0] * 255.0 for v in values[PROPERTY_ALPHA]]
        if constants[0] is None:
            if blends:
                self.warn("vertex colours' alpha dropped")
            constants = [255]
        size = None
        texture_name = "NULL"
        wrap = "0"
        kind = "opaque"
        if texture is not None:
            image = get(objects, texture["image"])
            alpha = image["format"] in (IMAGE_ALPHA, IMAGE_LUMINANCE_ALPHA, IMAGE_RGBA)
            if alpha and texture["blending"] == FUNC_REPLACE:
                constants = [255]
            name, w, h, kind = self.texture(image, threshold if alpha else 0, tint, blends)
            texture_name, size = "&" + name, (w, h)
            repeat = []
            if texture["wrap_s"] == WRAP_REPEAT:
                repeat.append("SR_3D_TEXTURE_REPEAT_U")
            if texture["wrap_t"] == WRAP_REPEAT:
                repeat.append("SR_3D_TEXTURE_REPEAT_V")
            wrap = " | ".join(repeat) or "0"

        transparencies = [1.0 - constant / 255.0 * alpha_factor if blends else 0.0 for constant in constants]
        transparency = fixed(transparencies[0])
        channel("TRANSPARENCY", [(t,) for t in transparencies])
        self.last_material_channels = [c for c in channels if any(v != c["values"][0] for v in c["values"])]
        fields = (
            "    .emissive = { " + ", ".join(fixed_text(fixed(c)) for c in emissive) + " },",
            "    .diffuse = { " + ", ".join(fixed_text(fixed(c)) for c in diffuse) + " },",
            "    .specular = { " + ", ".join(fixed_text(fixed(c)) for c in specular) + " },",
            f"    .shininess = {fixed_text(fixed(min(max(shininess, 0.0), 128.0)))},",
        ) + ((f"    .transparency = {fixed_text(transparency)},",) if transparency else ()) + (
            f"    .diffuse_map = {texture_name},",
            f"    .compositing = {' | '.join(flags) or '0'},",
            f"    .texture_blend = {blend},",
            f"    .texture_wrap = {wrap},",
            f"    .shading = {'SR_3D_SHADE_FLAT' if flat else 'SR_3D_SHADE_SMOOTH'},",
            "    .culling = " + {CULL_BACK: "SR_3D_CULL_BACK", CULL_FRONT: "SR_3D_CULL_FRONT"}.get(culling, "SR_3D_CULL_NONE") + ",",
            f"    .perspective = {'SR_3D_PERSPECTIVE_CORRECT' if perspective else 'SR_3D_PERSPECTIVE_AFFINE'},",
            f"    .depth_offset_factor = {fixed_text(offset[0])},",
            f"    .depth_offset_units = {fixed_text(offset[1])},",
        ) + ((f"    .layer = {layer(appearance)},",) if layer(appearance) else ())
        if fields not in self.materials:
            name = f"{self.name}_material{len(self.materials)}"
            self.materials[fields] = name
            self.material_text.append(f"static const sr_3d_material_t {name} = {{\n" + "\n".join(fields) + "\n};")
        blended = any(fixed(t) > 0 for t in transparencies) or blending == BLEND_ALPHA_ADD or kind == "alpha"
        return self.materials[fields], mode, size, blended

    # Vertex data.

    def vertex_array(self, objects, index):
        array = get(objects, index)
        if array is None:
            return None
        n = array["components"]
        v = array["values"]
        return [v[i * n:(i + 1) * n] for i in range(array["vertices"])], array["component_size"]

    def vertex_data(self, objects, vb):
        """A vertex buffer's arrays, decoded: positions and the first texture unit's coordinates
        (s, t, r) with their scale and bias, unit normals, unscaled, and (r, g, b, a) colours."""
        data = {"positions": None, "normals": None, "colors": None, "texcoords": None}
        positions = self.vertex_array(objects, vb["positions"])
        if positions is not None:
            scale, bias = vb["position_scale"], vb["position_bias"]
            data["positions"] = [[scale * p[a] + bias[a] for a in range(3)] for p in positions[0]]
        normals = self.vertex_array(objects, vb["normals"])
        if normals is not None:
            values, size = normals
            half = 127.5 if size == 1 else 32767.5
            data["normals"] = [[(2 * c + 1) / (2 * half) for c in n] for n in values]
        colors = self.vertex_array(objects, vb["colors"])
        if colors is not None:
            data["colors"] = [tuple(v & 255 for v in tuple(c[:3]) + ((c[3],) if len(c) > 3 else (255,))) for c in colors[0]]
        if vb["texcoords"]:
            texcoords = self.vertex_array(objects, vb["texcoords"][0][0])
            if texcoords is not None:
                bias, scale = vb["texcoords"][0][1], vb["texcoords"][0][2]
                data["texcoords"] = [(scale * t[0] + bias[0],
                                      scale * t[1] + bias[1] if len(t) > 1 else 0.0,
                                      scale * t[2] + bias[2] if len(t) > 2 else 0.0) for t in texcoords[0]]
        return data

    def morphed(self, objects, mesh, data):
        """A MorphingMesh's base arrays with its targets blended in at their initial weights:
        base + sum of weight * (target - base), each array a target has."""
        for index, weight in mesh["targets"]:
            target_vb = get(objects, index)
            if target_vb is None or weight == 0.0:
                continue
            target = self.vertex_data(objects, target_vb)
            for name in data:
                base, other = data[name], target[name]
                if base is None or other is None or len(other) < len(base):
                    continue
                data[name] = [tuple(b[c] + weight * (o[c] - b[c]) for c in range(len(b))) for b, o in zip(base, other)]
        if data["colors"] is not None:
            data["colors"] = [tuple(max(0, min(255, int(round(c)))) for c in color) for color in data["colors"]]
        return data

    # Animation.

    def bones(self, mesh, objects, chain, rest):
        """A skinned mesh's bones: each a function of a world time giving its transform in root
        space from the mesh at rest to the pose, and each source vertex's bones with their weights.
        A bone is a node its transform references name, the at-rest transform taken from the
        scene as stored; the mesh's node, bone 0, moves vertices on no bone."""
        rest_inverse = invert(rest)
        paths = {}

        def find(index, path, objects_of):
            o = get(objects_of, index)
            if o is None or id(o) in paths or o["kind"] not in (GROUP, WORLD, MESH, SKINNED_MESH, MORPHING_MESH, SPRITE3D, CAMERA, LIGHT):
                return
            if "external" in o:
                objects_of = o["external"]
            path = path + [(o, objects_of)]
            paths[id(o)] = path
            for child in o.get("children", ()):
                find(child, path, objects_of)

        find(mesh["skeleton"], [], objects)
        top = self.top
        poses = {}

        def pose_of(path, time):
            """The transform from a path's last node to the skeleton's parent's space."""
            key = (id(path[-1][0]), time)
            if key not in poses:
                local, _ = local_transform(path[-1][0], path[-1][1], time, self.warn)
                poses[key] = local if len(path) == 1 else multiply(pose_of(path[:-1], time), local)
            return poses[key]

        mesh_poses = {}

        def mesh_pose(time):
            if time not in mesh_poses:
                mesh_poses[time] = chain_transform(top, chain, time, self.warn)
            return mesh_poses[time]

        def mesh_bone(time):
            world, visible = mesh_pose(time)
            return multiply(world, rest_inverse), visible

        functions = [mesh_bone]
        tracks = chain_tracks(chain)
        tracked = {id(o) for o, _ in chain}
        bone_of = {}
        weights = {}
        for node_index, first, count, weight in mesh["bones"]:
            node = get(objects, node_index)
            if node is None or id(node) not in paths or weight <= 0:
                if node is not None and id(node) not in paths:
                    self.warn("bones outside their mesh's skeleton dropped")
                continue
            if id(node) not in bone_of:
                path = paths[id(node)]
                at_rest_inverse = invert(chain_transform(identity(), path, None, self.warn)[0])
                if at_rest_inverse is None:
                    self.warn("bones scaled to nothing at rest dropped")
                    continue
                bone_of[id(node)] = len(functions)
                for o, objects_of in path:
                    if id(o) not in tracked:
                        tracked.add(id(o))
                        tracks += node_tracks(o, objects_of)

                def bone(time, path=path, at_rest_inverse=at_rest_inverse):
                    world, visible = mesh_pose(time)
                    return multiply(multiply(multiply(world, pose_of(path, time)), at_rest_inverse), rest_inverse), visible

                functions.append(bone)
            b = bone_of[id(node)]
            for v in range(first, first + count):
                on = weights.setdefault(v, {})
                on[b] = on.get(b, 0) + weight
        if len(functions) > 255:
            raise M3GError("a skin of more than 255 bones")
        return functions, weights, tracks

    def animate(self, functions, times, sample_points, size):
        """Each bone's key frames at times, picked down to those a blend of their neighbours
        doesn't reproduce: (kept times, frames of (rotation, translation, scale) for each bone)."""
        frames = []
        for time in times:
            frame = []
            for function in functions:
                matrix, visible = function(time)
                q, t, s, error = decompose(matrix)
                if error > 0.01:
                    self.warn("non-uniform scales and shears in animation taken as uniform")
                if error < 0:
                    self.warn("mirroring in animation dropped")
                if not visible:
                    s = 0.0
                frame.append((q, t, s))
            frames.append(frame)
        tolerance = TOLERANCE * size
        tolerance_squared = tolerance * tolerance
        # Each frame's sample points posed by each bone, which a blend must come within tolerance of.
        posed = []
        for frame in frames:
            matrices = [bone_matrix(bone) for bone in frame]
            posed.append([[apply_matrix(matrices[bone], p) for p in points] for bone, points in enumerate(sample_points)])

        def reproduces(a, b, k):
            f = (times[k] - times[a]) / (times[b] - times[a])
            for bone, points in enumerate(sample_points):
                if not points:
                    continue
                m = bone_matrix(blend_bone(frames[a][bone], frames[b][bone], f))
                for (x, y, z), (tx, ty, tz) in zip(points, posed[k][bone]):
                    dx = m[0] * x + m[1] * y + m[2] * z + m[3] - tx
                    dy = m[4] * x + m[5] * y + m[6] * z + m[7] - ty
                    dz = m[8] * x + m[9] * y + m[10] * z + m[11] - tz
                    if dx * dx + dy * dy + dz * dz > tolerance_squared:
                        return False
            return True

        kept = keep_frames(len(times), reproduces)
        if len(kept) == 2 and all(distance(p, q) <= tolerance for bone in range(len(sample_points))
                                  for p, q in zip(posed[kept[0]][bone], posed[kept[1]][bone])):
            kept = kept[:1]
        return [times[k] for k in kept], [frames[k] for k in kept], tolerance

    # Meshes.

    def convert_mesh(self, mesh, objects, chain, mesh_name, animated=True):
        vb = get(objects, mesh["vertex_buffer"])
        if vb is None or get(objects, vb["positions"]) is None:
            self.warn("a mesh without positions skipped")
            return False
        data = self.vertex_data(objects, vb)
        if mesh["kind"] == MORPHING_MESH:
            data = self.morphed(objects, mesh, data)
        positions, normals_array, colors, texcoords = data["positions"], data["normals"], data["colors"], data["texcoords"]
        default_color = tuple(vb["default_color"])

        # The pose the positions are stored in. A SkinnedMesh's is the scene as stored, or for a
        # node scaled to nothing there, as content hides one until an animation shows it, the
        # first time it is visible. A moved mesh's is its largest visible pose, so that its bone
        # only shrinks from there, as content hides a node by scaling it nearly to nothing and
        # back. Animated, each vertex is on bones whose key frames move it from there.
        world, _ = chain_transform(self.top, chain, None, self.warn)
        tracks = [t for t in chain_tracks(chain) if t["property"] in (PROPERTY_ORIENTATION, PROPERTY_SCALE, PROPERTY_TRANSLATION, PROPERTY_VISIBILITY)] if animated else []
        times, loops = timeline(tracks, self.warn) if tracks else ([], False)
        largest = abs(normal_matrix(world)[1])
        for time in times:
            if mesh["kind"] == SKINNED_MESH and largest > 0.0:
                break
            candidate, visible = chain_transform(self.top, chain, time, self.warn)
            size = abs(normal_matrix(candidate)[1])
            if visible and size > largest * 1.000001:
                world, largest = candidate, size
        normals_m, det = normal_matrix(world)
        if normals_m is None:
            self.warn("meshes scaled to nothing skipped")
            return False
        flip_all = det < 0
        functions, weights = None, {}
        runs = [((), times, loops)]  # Each clip: the controllers it leaves out, its times, whether it loops.
        if mesh["kind"] == SKINNED_MESH and animated:
            functions, weights, skin_tracks = self.bones(mesh, objects, chain, world)
            tracks = [t for t in skin_tracks if t["property"] in (PROPERTY_ORIENTATION, PROPERTY_SCALE, PROPERTY_TRANSLATION, PROPERTY_VISIBILITY)]
            if tracks and self.scene:
                # Its clip group's clips, which its node's animation plays too: that animation
                # poses the skin, so each of its clips ends and loops where the animation's does.
                group = self.group_of[id(tracks[0]["controller"])]
                runs = [(muted, clip_times, clip_loops) for _, muted, clip_times, clip_loops in self.clip_groups[group]]
                self.last_skin_group = group
            elif tracks:
                runs = [((), *timeline(tracks, self.warn))]
            else:
                functions = None
        elif tracks:
            rest_inverse = invert(world)
            top = self.top

            def rigid(time):
                pose, visible = chain_transform(top, chain, time, self.warn)
                return multiply(pose, rest_inverse), visible

            functions = [rigid]

        # The alpha factor the mesh's node and its ancestors multiply, as stored.
        alpha_factor = 1.0
        for o, _ in chain:
            alpha_factor *= o.get("alpha_factor", 255) / 255.0
        if any(t["property"] == PROPERTY_ALPHA for t in chain_tracks(chain)):
            self.warn("animation of nodes' alpha factors dropped: their values as stored")
        if colors is not None:
            alphas = {c[3] for c in colors}
            vertex_alpha = alphas.pop() if len(alphas) == 1 else None
        else:
            vertex_alpha = default_color[3]

        # Each submesh: its material and the strips it keeps, remapped onto the vertices used,
        # opaque before blended within each layer, layers in order, as M3G draws them.
        # A vertex is (source index, texture transform), so that submeshes whose textures have
        # different transforms don't share its coordinates.
        vertex_of = {}
        vertices = []
        submeshes = []
        for index_buffer, appearance_index in mesh["submeshes"]:
            strips = get(objects, index_buffer)
            appearance = get(objects, appearance_index)
            if strips is None or appearance is None:
                continue
            mode_hint = "vertex" if colors is not None else default_color[:3]
            material, mode, size, blended = self.material(objects, appearance, texcoords is not None, mode_hint, vertex_alpha, alpha_factor)
            texture = None
            if size is not None:
                texture = get(objects, appearance["textures"][0])
            transform = texture["transform"] if texture is not None and texture["transform"] != identity() else None
            motion = self.texture_motion(texture, objects) if texture is not None else None
            if motion is not None:
                transform = motion[0]
            # What animates it: a Material's channels, and a Texture2D's motion.
            surface = (get(objects, appearance["material"]), self.last_material_channels, texture, motion)
            polygon = get(objects, appearance["polygon_mode"])
            flip = flip_all != bool(polygon and polygon["winding"] == WINDING_CW)
            out_strips = []
            at = 0
            for length in strips["lengths"]:
                strip = strips["indices"][at:at + length]
                at += length
                if any(i >= len(positions) for i in strip):
                    raise M3GError("a strip index beyond its vertex buffer")
                if flip:
                    strip = strip[::-1] if length % 2 == 1 else [strip[0]] + strip
                mapped = []
                for i in strip:
                    key = (i, id(transform) if transform is not None else None)
                    if key not in vertex_of:
                        vertex_of[key] = len(vertices)
                        vertices.append((i, transform))
                    mapped.append(vertex_of[key])
                out_strips.append(mapped)
            submeshes.append(((layer(appearance), blended), (material, mode, size, out_strips, surface)))
        submeshes = [submesh for _, submesh in sorted(submeshes, key=lambda s: s[0])]
        if not submeshes or len(vertices) == 0:
            return False
        if len(vertices) > 65535:
            raise M3GError("a mesh with more than 65535 vertices")

        # A skin's vertices: each on its two heaviest bones, those on one first.
        skin_vertices = None
        if functions is not None:
            skin_vertices = []
            for i, _ in vertices:
                on = sorted(weights.get(i, {0: 1}).items(), key=lambda bw: (-bw[1], bw[0]))
                if len(on) > 2:
                    self.warn("vertices on more than two bones keep their heaviest two")
                total = sum(w for _, w in on[:2])
                second = int(round(255.0 * on[1][1] / total)) if len(on) > 1 else 0
                skin_vertices.append((on[0][0], on[1][0] if second else on[0][0], second))
            order = sorted(range(len(vertices)), key=lambda v: (skin_vertices[v][2] != 0, v))
            new_index = {old: new for new, old in enumerate(order)}
            vertices = [vertices[old] for old in order]
            skin_vertices = [skin_vertices[old] for old in order]
            submeshes = [(m, mode, s, [[new_index[v] for v in strip] for strip in strips], surface) for m, mode, s, strips, surface in submeshes]

        points = [transform_point(world, positions[i]) for i, _ in vertices]
        self.last_bounds = ([min(p[a] for p in points) for a in range(3)], [max(p[a] for p in points) for a in range(3)])

        skin = None
        reach = 0.0
        if functions is not None:
            # Each bone's vertices' bounding box corners: where its frames are checked.
            sample_points = []
            for b in range(len(functions)):
                mine = [points[v] for v, sv in enumerate(skin_vertices) if b in sv[:2]]
                if not mine:
                    sample_points.append([])
                    continue
                lo = [min(p[a] for p in mine) for a in range(3)]
                hi = [max(p[a] for p in mine) for a in range(3)]
                sample_points.append([[(lo, hi)[(k >> a) & 1][a] for a in range(3)] for k in range(8)])
            size = max(max(p[a] for p in points) - min(p[a] for p in points) for a in range(3)) or 1.0
            clips = []
            for muted, clip_times, clip_loops in runs:
                sample_clip(muted)
                clip_functions = self.bones(mesh, objects, chain, world)[0] if muted else functions
                clips.append((*self.animate(clip_functions, clip_times, sample_points, size), clip_loops))
            sample_clip(())
            kept_times, frames, tolerance, loops = clips[0]
            rest_pose = ((0.0, 0.0, 0.0, 1.0), (0.0, 0.0, 0.0), 1.0)
            if len(clips) == 1 and len(frames) == 1 and mesh["kind"] != SKINNED_MESH:
                # Animated to one pose: stored in it, if it is visible and mirrors as the rest does.
                pose, visible = chain_transform(self.top, chain, kept_times[0], self.warn)
                pose_normals, pose_det = normal_matrix(pose)
                if visible and pose_normals is not None and (pose_det < 0) == flip_all:
                    world, normals_m = pose, pose_normals
                    points = [transform_point(world, positions[i]) for i, _ in vertices]
                    frames = [[rest_pose]]
            if len(clips) == 1 and len(frames) == 1 and all(distance(apply_bone(frames[0][bone], p), p) <= tolerance
                                                             for bone, points_of in enumerate(sample_points) for p in points_of):
                functions = None
            clips[0] = (kept_times, frames, tolerance, loops)
        if functions is not None:
            # The clips' key frames one after another, each clip (its first, its times, its
            # duration if it loops). A looping clip blends its last frame into its first.
            all_frames, clip_list = [], []
            for kept_times, frames, _, clip_loops in clips:
                duration = None
                if clip_loops and len(kept_times) > 1:
                    duration = kept_times[-1]
                    kept_times, frames = kept_times[:-1], frames[:-1]
                clip_list.append((len(all_frames), kept_times, duration))
                all_frames += frames
            if len(all_frames) > 65535:
                raise M3GError("a skin of more than 65535 key frames")
            for frame in all_frames:
                for _, t, s in frame:
                    if s > 32767.0 / FIXED_ONE:
                        raise ReachError("a bone scaled by 8 or more")
                    reach = max([reach] + [abs(c) for c in t])
            skin = (all_frames, clip_list)
        range_log2, center, stored, extents = store_positions(points, reach)
        if skin is not None:
            step = 2.0 ** (range_log2 - 15)
            if store_positions(points)[0] != range_log2:
                self.warn("positions coarsened for the reach of their bones' translations")
            # The bounding box holds every key frame: each bone's vertices' box, posed, holds its
            # vertices, and a vertex on two bones lies between its places on each.
            quantised = [[quantise_bone(bone, step) for bone in frame] for frame in skin[0]]
            for frame in quantised:
                for bone, corners in enumerate(sample_points):
                    m = bone_matrix(dequantise_bone(frame[bone], step))
                    for p in corners:
                        q = apply_matrix(m, p)
                        for a in range(3):
                            extents[a] = max(extents[a], int(math.ceil(abs(q[a] - center[a] / FIXED_ONE) * FIXED_ONE)))
            skin = (quantised, skin[1])

        normals = None
        lit_smooth = True
        if normals_array is not None and normals_m is not None:
            normals = []
            for i, _ in vertices:
                n = normals_array[i]
                n = [sum(normals_m[r * 3 + k] * n[k] for k in range(3)) for r in range(3)]
                length = math.sqrt(sum(c * c for c in n)) or 1.0
                normals.append([max(-127, min(127, int(math.floor(c / length * 127.0 + 0.5)))) for c in n])
        elif any(m is not None for m, _, _, _, _ in submeshes):
            lit_smooth = False

        uvs = None
        uv_scale = FIXED_ONE
        shift = [0, 0]
        if texcoords is not None and any(size is not None for _, _, size, _, _ in submeshes):
            raw = []
            for i, transform in vertices:
                s, u, r = texcoords[i]
                if transform is not None:
                    v4 = [transform[k * 4] * s + transform[k * 4 + 1] * u + transform[k * 4 + 2] * r + transform[k * 4 + 3] for k in range(4)]
                    q = v4[3] if v4[3] != 0.0 else 1.0
                    s, u = v4[0] / q, v4[1] / q
                raw.append((s, u))
            # sr_3d's coordinates start at 0: whole repeats are taken off, which repeating
            # textures don't see. What 65536 stands for is the largest left.
            shift = [math.floor(min(c[k] for c in raw)) for k in range(2)]
            shifted = [(c[0] - shift[0], c[1] - shift[1]) for c in raw]
            if shift != [0, 0]:
                self.warn("texture coordinates below 0 moved by whole repeats (wrong for clamped textures)")
            reach = max(max(c) for c in shifted)
            uv_scale = max(FIXED_ONE, int(math.ceil(reach * FIXED_ONE)))
            uvs = [[max(0, min(65535, int(math.floor(c[k] * FIXED_ONE / uv_scale * 65535.0 + 0.5)))) for k in range(2)] for c in shifted]
            widest = max(max(s) for _, _, s, _, _ in submeshes if s is not None)
            if uv_scale / FIXED_ONE * widest >= TEXCOORD_MAX_TEXELS:
                self.warn("texture coordinates repeat too far for sr_3d (2^19 texels)")

        # Colours: the vertex colours' palette, and an entry for each colour a lit material's
        # triangles take in their place (triangle_colors).
        palette, vertex_colors = [], None
        if colors is not None:
            palette, indices, quantised = quantise_colors([colors[i] for i, _ in vertices])
            if quantised:
                self.warn("more than 256 vertex colours quantised")
            vertex_colors = indices
        fixed_colors = {}
        for _, mode, _, _, _ in submeshes:
            if mode == "vertex":
                continue
            if colors is None and mode == default_color[:3]:
                continue
            if mode not in fixed_colors:
                entry = tuple(mode) + (255,)
                if entry in palette:
                    fixed_colors[mode] = palette.index(entry)
                elif len(palette) < 256:
                    fixed_colors[mode] = len(palette)
                    palette.append(entry)
                else:
                    fixed_colors[mode] = min(range(len(palette)), key=lambda k: sum((palette[k][c] - entry[c]) ** 2 for c in range(3)))

        name = f"{self.name}_{mesh_name}"
        lines = []
        lines.append(f"static const int16_t {name}_positions[] PROGMEM = {{")
        lines += [f"    {v[0]}, {v[1]}, {v[2]}," for v in stored]
        lines.append("};")
        if normals is not None:
            lines.append(f"static const int8_t {name}_normals[] PROGMEM = {{")
            lines += [f"    {n[0]}, {n[1]}, {n[2]}," for n in normals]
            lines.append("};")
        if uvs is not None:
            lines.append(f"static const uint16_t {name}_texcoords0[] PROGMEM = {{")
            lines += [f"    {t[0]}, {t[1]}," for t in uvs]
            lines.append("};")
        if palette:
            lines.append(f"static const uint8_t {name}_colors[] PROGMEM = {{")
            lines += [f"    {c[0]}, {c[1]}, {c[2]}, {c[3]}," for c in palette]
            lines.append("};")
        if vertex_colors is not None:
            lines.append(f"static const uint8_t {name}_vertex_colors[] PROGMEM = {{")
            lines += ["    " + ", ".join(str(v) for v in vertex_colors[k:k + 32]) + "," for k in range(0, len(vertex_colors), 32)]
            lines.append("};")
        submesh_lines = []
        part = 0
        self.last_surfaces = []  # (its clip group, its channels) for each submesh's surfaces that change.
        for material, mode, size, strips, (m3g_material, material_channels, texture, motion) in submeshes:
            if not lit_smooth and material is not None:
                material = self.flat_material(material)
            texture_channels = []
            if motion is not None and material is not None:
                material, texture_channels = self.moving_material(material, motion, shift, size, uv_scale / FIXED_ONE)
            # A submesh's strips take at most 65535 indices.
            groups, current, count = [], [], 0
            for s in strips:
                if count + len(s) > 65535 and current:
                    groups.append(current)
                    current, count = [], 0
                current.append(s)
                count += len(s)
            if current:
                groups.append(current)
            for group in groups:
                indices = [i for s in group for i in s]
                lines.append(f"static const uint16_t {name}_strips{part}[] PROGMEM = {{")
                lines += ["    " + ", ".join(str(v) for v in indices[k:k + 16]) + "," for k in range(0, len(indices), 16)]
                lines.append("};")
                lines.append(f"static const uint16_t {name}_strip_lengths{part}[] PROGMEM = {{")
                lengths = [len(s) for s in group]
                lines += ["    " + ", ".join(str(v) for v in lengths[k:k + 16]) + "," for k in range(0, len(lengths), 16)]
                lines.append("};")
                entry = [
                    f"        .strips = {name}_strips{part}, .strips_count = {len(indices)},",
                    f"        .strip_lengths = {name}_strip_lengths{part}, .strip_lengths_count = {len(lengths)},",
                ]
                if mode != "vertex" and mode in fixed_colors:
                    triangles = len(indices) - 2 * len(lengths)
                    lines.append(f"static const uint8_t {name}_triangle_colors{part}[{triangles}] PROGMEM = {{")
                    value = fixed_colors[mode]
                    lines += ["    " + ", ".join([str(value)] * min(32, triangles - k)) + "," for k in range(0, triangles, 32)]
                    lines.append("};")
                    entry.append(f"        .triangle_colors = {name}_triangle_colors{part},")
                entry.append(f"        .material = {'&' + material if material else 'NULL'},")
                submesh_lines.append("    {\n" + "\n".join(entry) + "\n    },")
                for o, channels in ((m3g_material, material_channels), (texture, texture_channels)):
                    if channels and material is not None:
                        self.last_surfaces.append((self.surface_group[id(o)], [{**c, "submesh": part} for c in channels]))
                part += 1
        if part > 32:
            raise M3GError(f"a mesh with {part} submeshes: sr_3d draws at most 32 (SR_3D_MESH_MAX_SUBMESHES)")
        lines.append(f"static const sr_3d_submesh_t {name}_submeshes[] PROGMEM = {{")
        lines += submesh_lines
        lines.append("};")
        if skin is not None:
            frames, clip_list = skin
            bones_count = len(frames[0])
            rigid = sum(1 for _, _, w in skin_vertices if w == 0)
            lines.append(f"static const sr_3d_skin_vertex_t {name}_skin_vertices[] PROGMEM = {{")
            lines += ["    " + " ".join(f"{{ {{ {b0}, {b1} }}, {w} }}," for b0, b1, w in skin_vertices[k:k + 8]) for k in range(0, len(skin_vertices), 8)]
            lines.append("};")
            lines.append(f"static const int16_t {name}_skin_frames[] PROGMEM = {{")
            for frame in frames:
                lines.append("    " + " ".join(", ".join(str(v) for v in bone) + "," for bone in frame))
            lines.append("};")
            lines.append(f"static const sr_3d_skin_t {name}_skin PROGMEM = {{")
            lines.append(f"    .vertices = {name}_skin_vertices, .rigid_count = {rigid},")
            lines.append(f"    .frames = {name}_skin_frames, .frames_count = {len(frames)}, .bones_count = {bones_count},")
            lines.append("};")
            # Each clip from its own start: flattened, the world time from 0, which it plays in step
            # with the file's other meshes; in a scene, its clip group's clip of the same index.
            clip_lines = []
            for k, (first_frame, frame_times, duration) in enumerate(clip_list):
                count = (clip_list[k + 1][0] if k + 1 < len(clip_list) else len(frames)) - first_frame
                entries = [fixed(t / 1000.0) for t in frame_times] + ([fixed(duration / 1000.0)] if duration is not None else [])
                lines.append(f"static const sr_fixed_t {name}_frame_times{k if k else ''}[] PROGMEM = {{")
                lines += ["    " + ", ".join(fixed_text(e) for e in entries[j:j + 4]) + "," for j in range(0, len(entries), 4)]
                lines.append("};")
                clip_lines.append(f"    {{ .frame_times = {name}_frame_times{k if k else ''}, .frames_per_second = 0, .first_frame = {first_frame}, "
                                  f".frames_count = {count}, .loops = {'true' if duration is not None else 'false'} }},")
            lines.append(f"static const sr_3d_animation_clip_t {name}_clips[] PROGMEM = {{")
            lines += clip_lines
            lines.append("};")
        lines.append(f"const sr_3d_mesh_t {name}_mesh PROGMEM = {{")
        lines.append(f"    .positions = {name}_positions, .vertices_count = {len(vertices)},")
        lines.append(f"    .positions_range_log2 = {range_log2}, .positions_center = {{ {', '.join(fixed_text(c) for c in center)} }},")
        lines.append(f"    .positions_extents = {{ {', '.join(fixed_text(e) for e in extents)} }},")
        if normals is not None:
            lines.append(f"    .normals = {name}_normals,")
        if skin is not None:
            lines.append(f"    .skin = &{name}_skin,")
            lines.append(f"    .clips = {name}_clips, .clips_count = {len(clip_list)},")
        if uvs is not None:
            lines.append(f"    .texcoords0 = {name}_texcoords0,")
            lines.append(f"    .texcoords0_scale = {fixed_text(uv_scale)},")
        if palette:
            lines.append(f"    .colors = {name}_colors, .colors_count = {len(palette)},")
        if vertex_colors is not None:
            lines.append(f"    .vertex_colors = {name}_vertex_colors,")
        lines.append(f"    .color = {{ {', '.join(str(c) for c in default_color)} }},")
        lines.append(f"    .submeshes = {name}_submeshes, .submeshes_count = {part},")
        lines.append("};")
        self.mesh_text.append("\n".join(lines))
        self.mesh_names.append(name)
        self.last_skinned = skin is not None
        return True

    def flat_material(self, material):
        """The same material shaded flat: a mesh without normals can't be lit smooth."""
        self.warn("meshes without normals shaded flat")
        return self.changed_material(material, lambda fields: tuple(f.replace("SR_3D_SHADE_SMOOTH", "SR_3D_SHADE_FLAT") for f in fields))

    def changed_material(self, material, change):
        """The name of a material with change() made to its fields."""
        fields = change(next(fields for fields, name in self.materials.items() if name == material))
        if fields not in self.materials:
            name = f"{self.name}_material{len(self.materials)}"
            self.materials[fields] = name
            self.material_text.append(f"static const sr_3d_material_t {name} = {{\n" + "\n".join(fields) + "\n};")
        return self.materials[fields]

    def moving_material(self, material, motion, shift, size, reach):
        """The same material with an animated texture's scale and offset as its first clip starts,
        and the channels of what changes of them. shift is the whole repeats taken off the mesh's
        texture coordinates, which the offset puts back, scaled; reach the largest coordinate. A
        blend comes within half a texel."""
        _, scales, translations = motion
        # Never 0, which stands for 1.
        scale = [tuple(fixed(c) or 1 for c in s) for s in scales]
        offset = [tuple(fixed(t[k] + shift[k] * s[k]) for k in range(2)) for t, s in zip(translations, scales)]
        fields = []
        if scale[0] != (FIXED_ONE, FIXED_ONE):
            fields.append("    .texcoord_scale = { " + ", ".join(fixed_text(c) for c in scale[0]) + " },")
        if offset[0] != (0, 0):
            fields.append("    .texcoord_offset = { " + ", ".join(fixed_text(c) for c in offset[0]) + " },")
        if fields:
            material = self.changed_material(material, lambda old: old + tuple(fields))
        texel = 0.5 * FIXED_ONE / max(size)
        channels = [{"property": "SR_3D_NODE_CHANNEL_TEXCOORD_SCALE", "values": scale, "tolerance": max(texel / reach, 1.0)},
                    {"property": "SR_3D_NODE_CHANNEL_TEXCOORD_OFFSET", "values": offset, "tolerance": max(texel, 1.0)}]
        return material, [c for c in channels if any(v != c["values"][0] for v in c["values"])]

    # Sprites.

    def crop_image(self, image, crop, alpha_factor, opaque):
        """A sprite's crop as an RGBA image of its own: mirrored where its width or height is
        negative, its texels outside the image alpha 0, as M3G has them fail the alpha test, and
        each alpha times alpha_factor. opaque makes the alpha of every texel inside the image 255,
        for an appearance that neither blends nor tests alpha, which ignores it."""
        x, y, w, h = crop
        key = (id(image), crop, alpha_factor, opaque)
        if key not in self.crops:
            texels = self.image_rgba(image)
            width, height = image["width"], image["height"]
            pixels = bytearray()
            for row in range(abs(h)):
                source_y = y + (abs(h) - 1 - row if h < 0 else row)
                for column in range(abs(w)):
                    source_x = x + (abs(w) - 1 - column if w < 0 else column)
                    if 0 <= source_x < width and 0 <= source_y < height:
                        r, g, b, a = texels[source_y * width + source_x]
                        pixels += bytes((r, g, b, 255 if opaque else int(a * alpha_factor + 0.5)))
                    else:
                        pixels += bytes(4)
            self.crops[key] = {"kind": IMAGE2D, "refs": [], "user_id": 0, "format": IMAGE_RGBA, "width": abs(w),
                               "height": abs(h), "palette": b"", "pixels": bytes(pixels)}
        return self.crops[key]

    def sheet(self, texture, x=0, y=0, w=0, h=0):
        """The C name of a sheet of one frame: a texture's crop, or with w 0 the whole texture."""
        fields = (f".image = &{texture},",) + ((f".x = {x}, .y = {y}, .w = {w}, .h = {h},",) if w else ())
        if fields not in self.sheets:
            name = f"{self.name}_sheet{len(self.sheets)}"
            self.sheets[fields] = name
            self.sheet_text.append(f"static const sr_sprite_sheet_t {name} PROGMEM = {{ " + " ".join(fields) + " };")
        return self.sheets[fields]

    def convert_sprite(self, sprite, objects, chain):
        """A Sprite3D as an sr_3d_sprite_t: (its layer, whether it blends, its fields' C text), or
        None for one that M3G doesn't draw or that is dropped. It is anchored at its centre, as
        M3G's; a scaled one's size is 1 by 1, times --scale, in a scene, where its node scales it, or
        flattened its node's x and y axes' lengths in the root's space; an unscaled one's is
        { 0, 0 }, its crop's size in pixels. Its image is a texture as a mesh's is,
        by its CompositingMode's blending and alpha threshold, flattened the alpha factor as stored
        in its alpha."""
        appearance = get(objects, sprite["appearance"])
        x, y, w, h = sprite["crop"]
        if appearance is None or w == 0 or h == 0:
            return None  # M3G draws neither.
        image = get(objects, sprite["image"])
        if image is None or image.get("pixels") is None:
            self.warn("sprites without a readable image dropped")
            return None
        blending, threshold, blends, flags = self.compositing(get(objects, appearance["compositing_mode"]))
        if "SR_3D_COLOR_WRITE_OFF" in flags:
            self.warn("sprites that write no colour dropped")
            return None
        if get(objects, appearance["fog"]) is not None and not self.scene:
            self.warn("fog dropped")

        # Flattened, the alpha factor its node and its ancestors multiply, as stored, which only
        # blending sees. In a scene the nodes' fades are it.
        alpha_factor = 1.0
        if not self.scene:
            for o, _ in chain:
                alpha_factor *= o.get("alpha_factor", 255) / 255.0
            if any(t["property"] == PROPERTY_ALPHA for t in chain_tracks(chain)):
                self.warn("animation of nodes' alpha factors dropped: their values as stored")
        if not blends:
            alpha_factor = 1.0

        # The crop as a sheet of the image's texture where it is inside the image; else, and
        # where the alpha factor scales the texels' alpha, as an image of its own.
        white = (255, 255, 255)
        has_alpha = image["format"] in (IMAGE_ALPHA, IMAGE_LUMINANCE_ALPHA, IMAGE_RGBA)
        width, height = image["width"], image["height"]
        if w > 0 and h > 0 and x >= 0 and y >= 0 and x + w <= width and y + h <= height and alpha_factor == 1.0:
            texture, _, _, kind = self.texture(image, threshold if has_alpha else 0, white, blends)
            sheet = self.sheet(texture) if (x, y, w, h) == (0, 0, width, height) else self.sheet(texture, x, y, w, h)
        else:
            # Without blending or an alpha threshold, alpha is ignored but the outside is cut out:
            # every texel inside opaque, and a threshold that cuts alpha 0 alone.
            opaque = not blends and not threshold
            crop = self.crop_image(image, (x, y, w, h), alpha_factor, opaque)
            texture, _, _, kind = self.texture(crop, 1 if opaque else threshold, white, blends)
            sheet = self.sheet(texture)

        size = (0, 0)
        if sprite["scaled"] and self.scene:
            size = (max(1, fixed(self.scale)),) * 2  # 0 would be its crop's size in pixels.
        elif sprite["scaled"]:
            m, _ = chain_transform(self.top, chain, None, self.warn)
            lengths = [math.sqrt(m[axis] ** 2 + m[4 + axis] ** 2 + m[8 + axis] ** 2) for axis in (0, 1)]
            if min(lengths) * FIXED_ONE < 0.5:
                self.warn("sprites scaled to nothing dropped")
                return None
            size = tuple(fixed(length) for length in lengths)
            if max(size) > 0x7fffffff:
                self.warn("sprites too large for sr_fixed_t dropped")
                return None
        fields = (
            f".sheet = &{sheet},",
            f".size = {{ {fixed_text(size[0])}, {fixed_text(size[1])} }},",
            ".anchor = SR_3D_SPRITE_CENTER,",
            f".compositing = {' | '.join(flags) or '0'},",
        ) + ((f".layer = {layer(appearance)},",) if layer(appearance) else ())
        return layer(appearance), kind == "alpha" or blending == BLEND_ALPHA_ADD, fields

    def convert_sprites(self, sprites):
        """Each sprite that differs from those before it, ordered as M3G draws them: by layer,
        those that don't blend before those that do in each, as a mesh's submeshes are. One is
        named as a mesh is, after its node: the first node it draws for."""
        ids = {}
        for sprite, _, _ in sprites:
            ids[sprite["user_id"]] = ids.get(sprite["user_id"], 0) + 1
        converted = []
        for sprite, objects, chain in sprites:
            result = self.convert_sprite(sprite, objects, chain)
            if result is None:
                continue
            index = next((i for i, o in enumerate(objects) if o is sprite), 0)
            uid = sprite["user_id"]
            node_name = f"id{uid}" if uid and ids[uid] == 1 else f"n{index}"
            if objects is not self.objects:
                node_name = f"x{len(converted)}_{node_name}"
            converted.append((result[0], result[1], len(converted), node_name, result[2]))
        for _, _, _, node_name, fields in sorted(converted):
            if fields in self.sprites:
                continue
            name = f"{self.name}_{node_name}"
            self.sprites[fields] = name
            self.sprite_names.append(name)
            self.sprite_text.append("\n".join([
                f"const sr_3d_sprite_t {name}_sprite PROGMEM = {{",
            ] + [f"    {field}" for field in fields] + [
                "};",
            ]))

    def convert(self, scale=1.0):
        """Flattens the file's meshes, every position times scale, and converts its sprites."""
        meshes, sprites = [], []
        seen = set()
        self.top = identity()
        self.top[0] = self.top[5] = self.top[10] = scale
        for root in root_indices(self.objects):
            walk(self.objects, root, [], meshes, sprites, self.warn, seen)
        dropped = {CAMERA: "cameras dropped", LIGHT: "lights dropped", BACKGROUND: "backgrounds dropped"}
        nodes = (GROUP, WORLD, MESH, SKINNED_MESH, MORPHING_MESH, SPRITE3D)
        for o in self.objects[1:]:
            if o is None:
                continue
            if o["kind"] in dropped:
                self.warn(dropped[o["kind"]])
            for track in node_tracks(o, self.objects):
                if track["property"] == PROPERTY_ALPHA and o["kind"] in nodes:
                    continue  # Reported by the meshes and sprites it fades.
                if track["property"] in PROPERTY_NAMES:
                    self.warn(f"animation of {PROPERTY_NAMES[track['property']]} dropped")
                elif o["kind"] not in nodes:
                    self.warn("animation of cameras, lights and textures dropped")
        ids = {}
        for mesh, _, _ in meshes:
            ids[mesh["user_id"]] = ids.get(mesh["user_id"], 0) + 1
        for mesh, objects, chain in meshes:
            index = next((i for i, o in enumerate(objects) if o is mesh), 0)
            uid = mesh["user_id"]
            mesh_name = f"id{uid}" if uid and ids[uid] == 1 else f"n{index}"
            if objects is not self.objects:
                mesh_name = f"x{len(self.mesh_names)}_{mesh_name}"
            try:
                self.convert_mesh(mesh, objects, chain, mesh_name)
            except ReachError:
                self.warn("animations a skin can't hold (beyond 16-bit positions, or bones scaled by 8 or more) dropped: the mesh as stored")
                self.convert_mesh(mesh, objects, chain, mesh_name, animated=False)
        self.convert_sprites(sprites)
        if self.sprite_names:
            self.warn("sprites unplaced: their nodes' positions and animation dropped")
        if not self.mesh_names and not self.sprite_names:
            raise M3GError("no meshes or sprites to draw")

    # Scenes.

    def placement_text(self, translation, rotation, scale, scale_animated=False):
        """A placement's C, its fields left 0 where they are the identity's; and whether a scale
        too small for sr_fixed_t hides it, which it doesn't when a channel animates the scale. The
        translation is scaled by --scale."""
        hidden = False
        fields = []
        t = []
        for c in translation:
            v = c * self.scale
            if abs(v) > FIXED_LIMIT:
                self.warn("translations beyond sr_fixed_t's range clamped: try --scale")
                v = math.copysign(FIXED_LIMIT, v)
            t.append(fixed(v))
        if any(t):
            fields.append(".position = { " + ", ".join(fixed_text(k) for k in t) + " }")
        q = matrix_quaternion(rotation)
        k = [int(round(c * QUATERNION_ONE)) for c in q]
        if k != [0, 0, 0, QUATERNION_ONE]:
            fields.append(".rotation = { " + ", ".join(f"{self.upper}_Q({c / QUATERNION_ONE!r})" for c in k) + " }")
        s = []
        for c in scale:
            v = fixed(c)
            if v == 0:
                hidden = not scale_animated
                v = 1 if c >= 0 else -1
            elif abs(c) > FIXED_LIMIT:
                v = int(math.copysign(2 ** 31 - 1, c))
            s.append(v)
        if hidden:
            self.warn("nodes scaled to nothing (under sr_fixed_t's step) hidden")
        if s != [FIXED_ONE] * 3:
            fields.append(".scale = { " + ", ".join(fixed_text(k) for k in s) + " }")
        return ("{ " + ", ".join(fields) + " }") if fields else None, hidden

    def foldable(self, o, objects, chain, local):
        """Whether a group can go, its transform, local, multiplied into its children's: one that
        nothing can find, change or hang from. A named one goes only with --fold, and an empty one
        never, as it is a placeholder. A group whose fold would shear a child, or that is above an
        animated one without a uniform scale, stays, as no one placement holds the product."""
        if o["kind"] not in (GROUP, WORLD) or (o["user_id"] and not self.fold) or not o.get("children"):
            return False
        if (o["tracks"] or o["alpha_factor"] != 255 or not o["rendering"] or not o["picking"] or o["scope"] != 0xffffffff
                or o.get("aligned") or id(o) in self.bone_ids or any(c["kind"] == SKINNED_MESH for c, _ in chain[:-1])):
            return False
        parts = placements(local)
        if len(parts) > 1:
            return False
        uniform = max(abs(c) for c in parts[0][2]) - min(abs(c) for c in parts[0][2]) <= 1e-6 * max(abs(c) for c in parts[0][2])
        for index in o["children"]:
            child = get(objects, index)
            if child is None or "transform" not in child:
                continue
            if child.get("tracks") and not uniform:
                return False
            if child["kind"] != SPRITE3D and len(placements(child["transform"])) == 1 and len(placements(multiply(local, child["transform"]))) > 1:
                return False
        return True

    def add_node(self, index, objects, parent, chain, folded=None):
        """A node and its subtree, parents first, into self.nodes: each the C of its fields. A node
        whose transform shears becomes two,
        the outer one holding its id and translation, the inner its object and its children.
        folded is the transform of the groups folded away above it, which its own is placed after.
        An animated node is placed as it is at time 0, and what of it moves is its channels."""
        o = get(objects, index)
        if o is None or id(o) in self.seen:
            return
        self.seen.add(id(o))
        if "external" in o:
            objects = o["external"]
        kind = o["kind"]
        if kind not in NODE_KINDS:
            return
        chain = chain + [(o, objects)]
        if o.get("aligned"):
            self.warn("node alignment dropped")
        if o["matrix"] is not None and o["matrix"][12:16] != [0.0, 0.0, 0.0, 1.0]:
            self.warn("projective node transforms taken as affine")
        local = o["transform"] if folded is None else multiply(folded, o["transform"])
        if self.foldable(o, objects, chain, local):
            self.folded += 1
            self.node_of[id(o)] = parent
            for child in o["children"]:
                self.add_node(child, objects, parent, chain, local)
            return
        group = self.node_group(o, objects)
        tracked = {t["property"] for t in node_tracks(o, objects)} & set(channel_properties(o)) if group is not None else set()
        samples = None
        held_samples = [{}]  # Likewise the values of its camera or light that are tracked.
        held_tracked = bool(tracked - set(CHANNEL_PROPERTIES))
        if tracked:
            # Its components at every time of each of its group's clips, one clip after another,
            # the groups folded above it taken into them: what it is placed as at its first clip's
            # start, and its channels.
            samples, held_samples = [], []
            for _, muted, times, _ in self.clip_groups[group]:
                sample_clip(muted)
                held_samples += [animated(o, objects, time, None) for time in times]
                samples += [self.folded_components(folded, *node_components(o, objects, time)) for time in times]
            sample_clip(())
            t, q, s, _, _, _ = samples[0]
            r = quaternion_matrix(q)
            parts = [(t, [r[i * 4 + c] for i in range(3) for c in range(3)], s)]
            if o["matrix"] is not None and o["matrix"] != identity():
                inner = placements(o["matrix"])
                parts += inner
                if len(inner) > 1:
                    self.sheared += 1
        elif folded is not None:
            parts = placements(local)
            if len(parts) > 1:
                self.sheared += 1
        elif o["matrix"] is None:
            # T R S as stored, exactly.
            angle_axis = o["orientation"]
            r = rotation(*angle_axis) if angle_axis is not None else identity()
            parts = [(o["translation"], [r[i * 4 + c] for i in range(3) for c in range(3)], tuple(o["scale"]))]
        else:
            parts = placements(o["transform"])
            if len(parts) > 1:
                self.sheared += 1

        uid = o["user_id"]
        name = None
        if uid:
            name = self.unique_name(self.names.get(uid, f"id{uid}".encode()))
        visible = samples[0][3] if samples is not None else bool(o["rendering"])
        flags = []
        if not visible:
            flags.append("SR_3D_NODE_HIDDEN")
        if not (samples[0][5] if samples is not None else o["picking"]):
            flags.append("SR_3D_NODE_UNPICKABLE")
        scope = o["scope"]
        if scope == 0:
            # M3G's scope 0 meets no camera, light or pick; sr_3d_node_t's 0 is all of them.
            flags = ["SR_3D_NODE_HIDDEN", "SR_3D_NODE_UNPICKABLE"]
            tracked -= {PROPERTY_VISIBILITY, PROPERTY_PICKABILITY}
        scope = 0 if scope in (0, 0xffffffff) else scope
        alpha_factor = int(round(samples[0][4] * 255.0)) if samples is not None else o["alpha_factor"]
        channels = self.node_channels(samples, tracked) if samples is not None else []
        scaled = any(c["property"] == "SR_3D_NODE_CHANNEL_SCALE" for c in channels)

        # What it holds.
        held, held_kind = None, "SR_3D_NODE_KIND_GROUP"
        self.last_bounds = None
        self.last_skinned = False
        self.last_skin_group = None
        self.last_surfaces = []
        if kind in (MESH, SKINNED_MESH, MORPHING_MESH):
            held = self.scene_mesh(o, objects)
            held_kind = "SR_3D_NODE_KIND_MESH" if held is not None else held_kind
        elif kind == SPRITE3D:
            held = self.scene_sprite(o, objects, chain)
            held_kind = "SR_3D_NODE_KIND_SPRITE" if held is not None else held_kind
        elif kind == CAMERA:
            # Once for all of its samples, by held_channels().
            held = self.scene_camera(o, scope, held_samples[0], (lambda message: None) if held_tracked else self.warn)
            held_kind = "SR_3D_NODE_KIND_CAMERA" if held is not None else held_kind
        elif kind == LIGHT:
            held = self.scene_light(o, scope, held_samples[0])
            held_kind = "SR_3D_NODE_KIND_LIGHT" if held is not None else held_kind
        posed = held is not None and held_kind == "SR_3D_NODE_KIND_MESH" and self.last_skinned
        bounds = self.last_bounds if held_kind == "SR_3D_NODE_KIND_MESH" else None

        first = len(self.nodes)
        for k, (translation, r, scale) in enumerate(parts):
            inner = k == len(parts) - 1
            placement, hidden = self.placement_text(translation, r, scale, k == 0 and scaled)
            fields = []
            if placement is not None:
                fields.append(f".placement = {placement}")
            if name is not None and k == 0:
                fields.append(f".id = 0x{self.node_names[name]:08x}u")
            if scope:
                fields.append(f".scope = 0x{scope:08x}u")
            if inner and held is not None:
                fields.append(f".object = {held}")
            if parent:
                fields.append(f".parent = {parent}")
            if inner and posed:
                fields.append(".animation = @ANIMATION@")  # Known once every node's channels are (node_animations()).
            if inner and held is not None:
                fields.append(f".kind = {held_kind}")
            node_flags = list(flags) if k == 0 else []
            if hidden:
                node_flags = ["SR_3D_NODE_HIDDEN", "SR_3D_NODE_UNPICKABLE"]
            if inner and posed:
                node_flags.append("SR_3D_NODE_SKIN_POSED_BY_ANIMATION")
                self.posed_skins.append((len(self.nodes), first if channels else None, self.last_skin_group))
            if node_flags:
                fields.append(f".flags = {' | '.join(dict.fromkeys(node_flags))}")
            if k == 0 and alpha_factor != 255:
                fields.append(f".fade = {255 - alpha_factor}")
            self.nodes.append("{ " + ", ".join(fields or [".kind = SR_3D_NODE_KIND_GROUP"]) + " },")
            m = [r[0] * scale[0], r[1] * scale[1], r[2] * scale[2], translation[0] * self.scale,
                 r[3] * scale[0], r[4] * scale[1], r[5] * scale[2], translation[1] * self.scale,
                 r[6] * scale[0], r[7] * scale[1], r[8] * scale[2], translation[2] * self.scale,
                 0.0, 0.0, 0.0, 1.0]
            self.node_info.append((parent, m, bounds if inner else None))
            parent = len(self.nodes) - 1
        if channels:
            self.channel_nodes.append((first, group, samples, channels))
        if held_kind == "SR_3D_NODE_KIND_MESH":
            # On the node that holds the mesh, the inner of two.
            self.channel_nodes += [(len(self.nodes) - 1, surface_group, None, surface) for surface_group, surface in self.last_surfaces]
        elif held is not None and held_tracked:
            held_channels = self.held_channels(o, held_samples)
            if held_channels:
                self.channel_nodes.append((len(self.nodes) - 1, group, None, held_channels))
        self.node_of[id(o)] = parent
        if len(self.nodes) > 65535:
            raise M3GError("more than 65535 nodes")
        for child in o.get("children", ()):
            self.add_node(child, objects, parent, chain)
        if kind == SKINNED_MESH:
            self.add_node(o["skeleton"], objects, parent, chain)

    def folded_components(self, folded, t, q, s, visible, alpha, pickable):
        """A node's components with the transform of groups folded away above it, folded, taken in.
        Their scale is uniform (foldable()), so the product is a placement still."""
        if folded is None:
            return t, q, s, visible, alpha, pickable
        (ft, fr, fs), = placements(folded)[:1]
        if max(fs) - min(fs) <= 1e-6 * max(abs(c) for c in fs):
            fq = matrix_quaternion(fr)
            t = tuple(sum(fr[r * 3 + c] * fs[c] * t[c] for c in range(3)) + ft[r] for r in range(3))
            return t, quaternion_multiply(fq, q), tuple(fs[0] * c for c in s), visible, alpha, pickable
        # Mirrored along some axes alone: taken apart again.
        parts = placements(multiply(folded, trs_matrix(t, q, s)))
        if len(parts) > 1:
            self.warn("animated nodes under folded groups that shear them taken without the shear")
        t, r, s = parts[0]
        return tuple(t), matrix_quaternion(r), tuple(s), visible, alpha, pickable

    def node_channels(self, samples, tracked):
        """A node's channels, for each of what is tracked whose values, as sr_3d_node_t holds them,
        change over the timeline: { property, values: at each of its times }."""
        channels = []
        if tracked & {PROPERTY_TRANSLATION}:
            values = []
            for t, _, _, _, _, _ in samples:
                v = []
                for c in t:
                    c *= self.scale
                    if abs(c) > FIXED_LIMIT:
                        self.warn("translations beyond sr_fixed_t's range clamped: try --scale")
                        c = math.copysign(FIXED_LIMIT, c)
                    v.append(fixed(c))
                values.append(tuple(v))
            channels.append(("SR_3D_NODE_CHANNEL_TRANSLATION", values))
        if tracked & {PROPERTY_ORIENTATION}:
            # Each the same way round as the one before, so that a blend takes the short way.
            values, before = [], None
            for _, q, _, _, _, _ in samples:
                if before is not None and sum(a * b for a, b in zip(q, before)) < 0.0:
                    q = tuple(-c for c in q)
                before = q
                values.append(tuple(int(round(c * QUATERNION_ONE)) for c in q))
            channels.append(("SR_3D_NODE_CHANNEL_ROTATION", values))
        if tracked & {PROPERTY_SCALE}:
            values = []
            for _, _, s, _, _, _ in samples:
                # Never 0, which no placement takes: the smallest step there is, nearly nothing.
                v = [fixed(c) or (1 if c >= 0 else -1) for c in s]
                values.append(tuple(min(max(c, -(2 ** 31 - 1)), 2 ** 31 - 1) for c in v))
            channels.append(("SR_3D_NODE_CHANNEL_SCALE", values))
        if tracked & {PROPERTY_VISIBILITY}:
            channels.append(("SR_3D_NODE_CHANNEL_VISIBLE", [(1 if visible else 0,) for _, _, _, visible, _, _ in samples]))
        if tracked & {PROPERTY_ALPHA}:
            channels.append(("SR_3D_NODE_CHANNEL_FADE", [(255 - int(round(alpha * 255.0)),) for _, _, _, _, alpha, _ in samples]))
        if tracked & {PROPERTY_PICKABILITY}:
            channels.append(("SR_3D_NODE_CHANNEL_PICKABLE", [(1 if pickable else 0,) for _, _, _, _, _, pickable in samples]))
        return [{"property": p, "values": values} for p, values in channels if any(v != values[0] for v in values)]

    def held_channels(self, o, samples):
        """The channels of the camera or light that a node holds, as node_channels(), each with how far
        a blend may stray, from what is tracked of it at each time."""
        if o["kind"] == LIGHT:
            channels = [("LIGHT_COLOR", [tuple(fixed(c) for c in self.light_color(o, sample)) for sample in samples], COLOR_TOLERANCE * FIXED_ONE)]
        else:
            notes = set()
            values = [tuple(fixed(c) for c in self.camera_values(o, sample, notes.add)) for sample in samples]
            for note in sorted(notes):
                self.warn(note)
            fovy, near, far = (max(share * min(v[k] for v in values), 1.0) for k, share in enumerate((FOVY_TOLERANCE, PLANE_TOLERANCE, PLANE_TOLERANCE)))
            channels = [("CAMERA_FOVY", [v[:1] for v in values], fovy), ("CAMERA_PLANES", [v[1:] for v in values], (near, far))]
        return [{"property": "SR_3D_NODE_CHANNEL_" + name, "values": values, "tolerance": tolerance} for name, values, tolerance in channels
                if any(v != values[0] for v in values)]

    def unique_name(self, name):
        """A node's name, entered in self.node_names: as it is, unless make_pack.py's define for it,
        <PREFIX>_NODE_<NAME> in capitals, is another name's, as for names that differ in case
        alone. Then it is renamed <name>_2 and on, and its id is that name's."""
        renamed, n = name, 1
        while True:
            key = re.sub(r"[^0-9A-Za-z]", "_", renamed.decode("latin-1")).upper()
            if self.node_defines.setdefault(key, renamed) == renamed:
                break
            n += 1
            renamed = name + f"_{n}".encode()
        if renamed != name:
            self.warn("node names that differ in case or punctuation alone renamed <name>_2 and on, their ids with them")
        self.node_names.setdefault(renamed, assets_hash(renamed))
        return renamed

    def scene_mesh(self, mesh, objects):
        """A mesh node's mesh, in its node's space, as its index in self.scene_meshes, or None if
        there is nothing to draw. Meshes the same as one before are that one."""
        for _, appearance_index in mesh["submeshes"]:
            appearance = get(objects, appearance_index)
            fog = get(objects, appearance["fog"]) if appearance is not None else None
            if fog is not None:
                self.fogs[id(fog)] = self.fogs.get(id(fog), (fog, 0))[0], self.fogs.get(id(fog), (fog, 0))[1] + 1
        index = next((i for i, o in enumerate(objects) if o is mesh), 0)
        uid = mesh["user_id"]
        mesh_name = f"id{uid}" if uid and self.mesh_ids.get(uid) == 1 else f"n{index}"
        if objects is not self.objects:
            mesh_name = f"x{len(self.scene_meshes)}_{mesh_name}"
        placeholder = "__m3g_mesh__"
        # Only a SkinnedMesh's bones need a skin: what moves a mesh whole is its node's channels.
        skinned = mesh["kind"] == SKINNED_MESH and bool(self.clip_groups)
        try:
            converted = self.convert_mesh(mesh, objects, [], placeholder, animated=skinned)
        except ReachError:
            self.warn("animations a skin can't hold (beyond 16-bit positions, or bones scaled by 8 or more) dropped: the mesh as stored")
            converted = self.convert_mesh(mesh, objects, [], placeholder, animated=False)
        if not converted:
            return None
        text = self.mesh_text.pop()
        self.mesh_names.pop()
        prefix = f"{self.name}_{placeholder}"
        if text in self.mesh_of_text:
            return self.mesh_of_text[text]
        name = f"{self.name}_{mesh_name}"
        self.mesh_text.append(text.replace(prefix, name))
        self.mesh_names.append(name)
        self.mesh_of_text[text] = len(self.scene_meshes)
        self.scene_meshes.append(name)
        return self.mesh_of_text[text]

    def scene_sprite(self, sprite, objects, chain):
        """A sprite node's sprite as its index in self.sprite_names, or None if there is nothing to
        draw. Sprites the same as one before are that one. Its fog counts towards the scene's."""
        appearance = get(objects, sprite["appearance"])
        fog = get(objects, appearance["fog"]) if appearance is not None else None
        result = self.convert_sprite(sprite, objects, chain)
        if result is None:
            return None
        if fog is not None:
            self.fogs[id(fog)] = fog, self.fogs.get(id(fog), (fog, 0))[1] + 1
        fields = result[2]
        if fields not in self.sprites:
            index = next((i for i, o in enumerate(objects) if o is sprite), 0)
            uid = sprite["user_id"]
            node_name = f"id{uid}" if uid and self.sprite_ids.get(uid) == 1 else f"n{index}"
            if objects is not self.objects:
                node_name = f"x{len(self.sprite_names)}_{node_name}"
            name = f"{self.name}_{node_name}"
            self.sprites[fields] = name
            self.sprite_names.append(name)
            self.sprite_text.append("\n".join([f"const sr_3d_sprite_t {name}_sprite PROGMEM = {{"] +
                                              [f"    {field}" for field in fields] + ["};"]))
        return self.sprite_names.index(self.sprites[fields])

    def camera_values(self, camera, tracked, warn):
        """A camera's field of view, or height, and its near and far planes, those in tracked, the
        values of its tracks at a time, in place of what is stored."""
        # What sr_3d's projections take, as asset packs check it: a perspective camera's field of view
        # under 180 degrees and its near plane 1/128 away at least, an orthographic one's height and
        # depth 1/64 at least.
        fovy, near, far = (tracked[p][0] if p in tracked else camera[field] for p, field in zip(CAMERA_PROPERTIES, ("fovy", "near", "far")))
        near, far = near * self.scale, far * self.scale
        perspective = camera["projection"] == PROJECTION_PERSPECTIVE
        if not perspective:
            fovy *= self.scale
        elif tracked and not 0.1 <= fovy <= 179.0:
            warn("animated fields of view kept from 0.1 to 179 degrees")
            fovy = min(max(fovy, 0.1), 179.0)
        if perspective and near < 1.0 / 128:
            warn("perspective cameras' near planes moved out to 1/128, sr_3d's nearest: try --scale")
            near = 1.0 / 128
        if not perspective:
            near = max(near, 0.0)
            if fovy < 1.0 / 64:
                warn("orthographic cameras' heights raised to 1/64, sr_3d's least: try --scale")
                fovy = 1.0 / 64
        if far - near < 1.0 / 64:
            warn("cameras' far planes moved past their near ones")
            far = near + 1.0 / 64
        return fovy, near, far

    def scene_camera(self, camera, scope, tracked, warn):
        """A camera's index in self.cameras, or None for one with a generic projection. tracked is what
        its tracks have as its first clip starts."""
        if camera["projection"] == PROJECTION_GENERIC:
            self.warn("cameras with generic projections dropped")
            return None
        fovy, near, far = self.camera_values(camera, tracked, warn)
        fields = [f".fovy = {fixed_text(fixed(fovy))}", f".near = {fixed_text(fixed(near))}", f".far = {fixed_text(fixed(far))}"]
        if scope:
            fields.append(f".scope = 0x{scope:08x}u")
        if camera["projection"] != PROJECTION_PERSPECTIVE:
            fields.append(".type = SR_3D_PROJECTION_ORTHOGRAPHIC")
        self.cameras.append("{ " + ", ".join(fields) + " },")
        return len(self.cameras) - 1

    @staticmethod
    def light_color(light, tracked):
        """A light's colour times its intensity, each in tracked, the values of its tracks at a time, in
        place of what is stored."""
        color = [min(max(c, 0.0), 1.0) for c in tracked[PROPERTY_COLOR][:3]] if PROPERTY_COLOR in tracked else [c / 255.0 for c in light["color"]]
        intensity = tracked[PROPERTY_INTENSITY][0] if PROPERTY_INTENSITY in tracked else light["intensity"]
        return [min(max(c * intensity, -FIXED_LIMIT), FIXED_LIMIT) for c in color]

    def scene_light(self, light, scope, tracked):
        """A light's index in self.lights. Its colour takes its intensity, and its attenuation
        --scale. tracked is what its tracks have as its first clip starts."""
        kind = node_light_type(light["mode"])
        if kind is None:
            self.warn("lights of an unknown mode dropped")
            return None
        fields = [".color = { " + ", ".join(fixed_text(fixed(c)) for c in self.light_color(light, tracked)) + " }"]
        if light["mode"] in (LIGHT_OMNI, LIGHT_SPOT):
            constant, linear, quadratic = light["attenuation"]
            attenuation = (constant, linear / self.scale, quadratic / (self.scale * self.scale))
            fields.append(".attenuation = { " + ", ".join(fixed_text(fixed(min(c, FIXED_LIMIT))) for c in attenuation) + " }")
        if light["mode"] == LIGHT_SPOT:
            fields.append(f".spot_angle = {fixed_text(fixed(light['spot_angle']))}")
            fields.append(f".spot_exponent = {fixed_text(fixed(light['spot_exponent']))}")
        if scope:
            fields.append(f".scope = 0x{scope:08x}u")
        fields.append(f".type = {kind}")
        self.lights.append("{ " + ", ".join(fields) + " },")
        return len(self.lights) - 1

    def background(self, background):
        """A World's Background as the scene's clear, colour and image: its crop as an image of its
        own, repeated or showing the colour outside the image, the image over the colour, so it is
        opaque."""
        if background is None:
            # M3G clears to black without a Background.
            return "SR_3D_SCENE_CLEAR_COLOR", (0, 0, 0), None
        color = tuple(background["color"][:3])
        clear = ("SR_3D_SCENE_CLEAR_COLOR" if background["color_clear"] else
                 "SR_3D_SCENE_CLEAR_Z_BUFFER" if background["depth_clear"] else "SR_3D_SCENE_CLEAR_NONE")
        if not background["color_clear"] and not background["depth_clear"]:
            self.warn("a background that clears neither colour nor depth: the scene clears nothing")
        elif not background["depth_clear"]:
            self.warn("a background that keeps the depth buffer clears it")
        image = get(self.objects, background["image"])
        x, y, w, h = background["crop"]
        if image is None or image.get("kind") != IMAGE2D or image.get("pixels") is None or w <= 0 or h <= 0:
            if background["image"]:
                self.warn("background images without readable pixels dropped")
            return clear, color, None
        if not background["color_clear"]:
            self.warn("a background image that clears no colour dropped")
            return clear, color, None
        texels = self.image_rgba(image)
        width, height = image["width"], image["height"]
        pixels = bytearray()
        for row in range(h):
            sy = y + row
            sy = sy % height if background["repeat_y"] else sy
            for column in range(w):
                sx = x + column
                sx = sx % width if background["repeat_x"] else sx
                if 0 <= sx < width and 0 <= sy < height:
                    r, g, b, a = texels[sy * width + sx]
                    pixels += bytes(((r * a + color[0] * (255 - a) + 127) // 255, (g * a + color[1] * (255 - a) + 127) // 255,
                                     (b * a + color[2] * (255 - a) + 127) // 255, 255))
                else:
                    pixels += bytes(color + (255,))
        crop = {"kind": IMAGE2D, "refs": [], "user_id": 0, "format": IMAGE_RGB, "width": w, "height": h, "palette": b"",
                "pixels": bytes(p for i, p in enumerate(pixels) if i % 4 != 3)}
        name, _, _, _ = self.texture(crop, 0, (255, 255, 255), False)
        return clear, color, name

    def fog(self):
        """The scene's fog: the one most submeshes use, linear, or None."""
        if not self.fogs:
            return None
        fog, _ = max(self.fogs.values(), key=lambda f: f[1])
        if len(self.fogs) > 1:
            self.warn("fogs other than the one most submeshes use dropped")
        if fog["mode"] == FOG_EXPONENTIAL:
            self.warn("exponential fog drawn linear, to where it is 95% thick")
            near, far = 0.0, 3.0 / fog["density"] if fog["density"] > 0 else FIXED_LIMIT
        else:
            near, far = fog["near"], fog["far"]
        near, far = max(0.0, near * self.scale), min(far * self.scale, FIXED_LIMIT)
        if fixed(far) <= fixed(near):
            far = near + 1.0 / FIXED_ONE
        return ("{ .color = { " + ", ".join(str(c) for c in fog["color"]) + " }, " +
                f".near_distance = {fixed_text(fixed(near))}, .far_distance = {fixed_text(fixed(far))} }}")

    def convert_scene(self, scale=1.0, fold=False):
        """The file's node tree as a prefab, each Mesh in its node's space and each Sprite3D placed
        by its node, and with a World a scene of it."""
        self.scene = True
        self.scale = scale
        self.fold = fold
        self.top = identity()
        self.top[0] = self.top[5] = self.top[10] = scale
        self.upper = self.name.upper()
        self.names = name_table(self.objects)
        self.nodes = ["{ .kind = SR_3D_NODE_KIND_GROUP },"]
        self.node_names = {}
        self.node_defines = {}
        self.node_of = {}
        self.seen = set()
        self.scene_meshes = []
        self.mesh_of_text = {}
        self.cameras, self.lights = [], []
        self.fogs = {}
        self.sheared = 0
        self.folded = 0
        self.posed_skins = []                        # (a skin's node, its outer node if that has channels or None, its clip group)
        self.node_info = [(None, identity(), None)]  # Each node's parent, placement as a matrix and mesh's bounds.
        # (node, its clip group, its components at each time of each clip, its channels), and for
        # each of its mesh's surfaces that change, (node, the surface's group, None, its channels).
        self.channel_nodes = []
        self.bone_ids = set()
        self.file_clips()
        for o in self.objects[1:]:
            if o is not None and o["kind"] == SKINNED_MESH:
                self.bone_ids.update(id(get(self.objects, b[0])) for b in o["bones"])
        self.mesh_ids, self.sprite_ids = {}, {}
        for o in self.objects[1:]:
            if o is not None and o["kind"] in (MESH, SKINNED_MESH, MORPHING_MESH) and o["user_id"]:
                self.mesh_ids[o["user_id"]] = self.mesh_ids.get(o["user_id"], 0) + 1
            elif o is not None and o["kind"] == SPRITE3D and o["user_id"]:
                self.sprite_ids[o["user_id"]] = self.sprite_ids.get(o["user_id"], 0) + 1
        roots = root_indices(self.objects)
        world = next((self.objects[i] for i in roots if self.objects[i]["kind"] == WORLD), None)
        for root in roots:
            self.add_node(root, self.objects, 0, [])
        self.animations = self.node_animations()
        for o in self.objects[1:]:
            if o is None:
                continue
            for track in node_tracks(o, self.objects):
                if id(o) in self.surface_group and track["property"] in SURFACE_PROPERTIES[o["kind"]]:
                    continue  # Channels, or reported by what draws it.
                if o["kind"] in NODE_KINDS and track["property"] in channel_properties(o):
                    continue
                if track["property"] in PROPERTY_NAMES:
                    self.warn(f"animation of {PROPERTY_NAMES[track['property']]} dropped")
                elif o["kind"] not in NODE_KINDS:
                    self.warn("animation of textures that no mesh draws dropped")
        if len(self.nodes) == 1:
            raise M3GError("no nodes")
        self.world = world
        if world is not None:
            camera = get(self.objects, world["camera"])
            self.camera_node = self.node_of.get(id(camera), 0) if camera is not None else 0
            if camera is None:
                self.warn("a World without an active camera: the scene has none")
            self.clear, self.background_color, self.background_image = self.background(get(self.objects, world["background"]))
        self.fog_text = self.fog()
        if self.fog_text is not None and world is None:
            self.warn("fog dropped, as there is no World for a scene")

    def file_clips(self):
        """self.clip_groups and self.group_of: the controllers that drive nodes, grouped where they
        drive the same nodes, a skin's node and its skeleton's counting as one. Where a group's
        controllers drive the same property of a node, as content's characters hold their actions,
        each is a clip, played alone; otherwise they are one clip, played together. Each clip is
        (its name, the ids of the group's controllers it leaves out, the world times to sample it at,
        whether it loops), named after its controller's userID, or else clip<k>. self.group_of maps a
        controller's id to its group's index, and self.surface_group a Material's or Texture2D's.

        A surface that a character's actions drive too plays in their clips, cut to their length.
        Any other plays in the group of the nodes that its controllers drive only if that lasts as
        long, or else in one of its own: content has one controller drive a whole scene, its
        textures scrolling round many times while its nodes move once."""
        drives = {}    # id(controller) -> (controller, {(id(node), property)}, [tracks])
        drivers = {}   # id(node) -> [id(controller)]
        units = []     # The nodes of each skin: its own and its skeleton's.
        for objects in [self.objects] + [o["external"] for o in self.objects[1:] if o is not None and "external" in o]:
            for o in objects[1:]:
                if o is None or o["kind"] not in NODE_KINDS:
                    continue
                for track in node_tracks(o, objects):
                    if track["property"] not in channel_properties(o):
                        continue
                    c = track["controller"]
                    entry = drives.setdefault(id(c), (c, set(), []))
                    entry[1].add((id(o), track["property"]))
                    entry[2].append(track)
                    drivers.setdefault(id(o), []).append(id(c))
                if o["kind"] == SKINNED_MESH:
                    unit, stack = [id(o)], [(o["skeleton"], objects)]
                    while stack:
                        index, objects_of = stack.pop()
                        n = get(objects_of, index)
                        if n is None or n["kind"] not in NODE_KINDS or id(n) in unit:
                            continue
                        unit.append(id(n))
                        stack += [(child, n.get("external", objects_of)) for child in n.get("children", ())]
                    units.append(unit)
        leader = {c: c for c in drives}

        def find(c):
            while leader[c] != c:
                leader[c] = leader[leader[c]]
                c = leader[c]
            return c

        for unit in list(drivers.values()) + [[c for n in unit for c in drivers.get(n, ())] for unit in units]:
            for c in unit[1:]:
                leader[find(c)] = find(unit[0])
        groups = {}
        for c in drives:
            groups.setdefault(find(c), []).append(c)
        self.clip_groups, self.group_of = [], {}
        used = {}  # A clip's name, as make_pack.py's define has it, -> its index in its animations.
        members = [(controllers, drives, True) for controllers in groups.values()]
        guests = {}  # A group's index -> the tracks of the surfaces that play in it.
        self.surface_group = {}

        def silent(_):
            pass

        def ends(tracks):
            times, loops = timeline(tracks, silent)
            return int(round(times[-1])), loops

        surfaces = {}  # (its controllers, how long it lasts, whether it loops) -> its group's index
        for surface, tracks in self.surfaces():
            controllers = list(dict.fromkeys(id(t["controller"]) for t in tracks))
            joined = None
            lasts = ends(tracks)
            for index, (others, _, _) in enumerate(members[:len(groups)]):
                if not set(controllers) & set(others):
                    continue
                acts = any(drives[a][1] & drives[b][1] for i, a in enumerate(others) for b in others[i + 1:])
                if acts or ends([t for c in others for t in drives[c][2]]) == lasts:
                    joined = index
                    break
            if joined is not None:
                guests.setdefault(joined, []).extend(tracks)
            else:
                joined = surfaces.setdefault((frozenset(controllers), *lasts), len(members))
                if joined == len(members):
                    members.append((controllers, {t_id: (None, set(), []) for t_id in controllers}, False))
                for track in tracks:
                    c = track["controller"]
                    _, driven, driving = members[joined][1][id(c)]
                    driven.add((id(surface), track["property"]))
                    driving.append(track)
                    members[joined][1][id(c)] = (c, driven, driving)
            self.surface_group[id(surface)] = joined
        for controllers, drives, of_nodes in members:
            pairs = [(a, b) for i, a in enumerate(controllers) for b in controllers[i + 1:]]
            overlaps = [bool(drives[a][1] & drives[b][1]) for a, b in pairs]
            if any(overlaps):
                if not all(overlaps):
                    self.warn(f"controllers that share {'nodes' if of_nodes else 'materials or textures'} but not all their properties taken as clips, each played alone")
                runs = [[c] for c in controllers]
            else:
                runs = [controllers]
            clips = []
            for k, run in enumerate(runs):
                uid = drives[run[0]][0]["user_id"] if len(run) == 1 else 0
                name = self.names.get(uid, b"").decode("latin-1") if uid else ""
                key = re.sub(r"[^0-9A-Za-z]", "_", name).upper()
                if not name or used.setdefault(key, k) != k:
                    if name:
                        self.warn("clips whose names stand for other indices elsewhere named clip<k>")
                    name = f"clip{k}"
                    used.setdefault(name.upper(), k)
                tracks = [t for c in run for t in drives[c][2]]
                muted = frozenset(c for c in controllers if c not in run)
                times, loops = timeline(tracks, self.warn, [t for t in guests.get(len(self.clip_groups), ()) if id(t["controller"]) not in muted])
                clips.append((name, muted, times, loops))
            if of_nodes:
                for c in controllers:
                    self.group_of[c] = len(self.clip_groups)
            self.clip_groups.append(clips)

    def surfaces(self):
        """The animated Materials and Texture2Ds that the file's meshes draw with, each (it, the
        tracks of what sr_3d_node_channel_t holds of it)."""
        found = {}
        for objects in [self.objects] + [o["external"] for o in self.objects[1:] if o is not None and "external" in o]:
            for o in objects[1:]:
                if o is None or o["kind"] not in (MESH, SKINNED_MESH, MORPHING_MESH):
                    continue
                for _, appearance_index in o["submeshes"]:
                    appearance = get(objects, appearance_index)
                    if appearance is None:
                        continue
                    for index in [appearance["material"]] + appearance["textures"][:1]:
                        surface = get(objects, index)
                        tracks = surface_tracks(surface, objects) if surface is not None else []
                        if tracks:
                            found[id(surface)] = (surface, tracks)
        return list(found.values())

    def node_group(self, o, objects):
        """The clip group whose controllers drive a node's channels, or None."""
        for track in node_tracks(o, objects):
            if track["property"] in channel_properties(o) and id(track["controller"]) in self.group_of:
                return self.group_of[id(track["controller"])]
        return None

    def node_animations(self):
        """The prefab's animations, each (the node it is played on, channels, key frames, clips,
        their names), each clip (its first frame, its frames' times, its duration if it loops), and
        each posed skin's node's .animation filled in.

        A clip group is split by key frames: each animated node's are its own, those a blend of
        their neighbours doesn't reproduce, and nodes that keep the same ones share an animation, so
        that a node that moves often doesn't store frames for those that don't; merge_animations()
        then joins them while that costs little. A group of one clip's are each played on the first
        of their nodes. A group of several clips' are all played on one node, so that a clip played
        there plays on all the group's: the nodes' nearest common ancestor, which a caller finds by
        its id if it has one, or else the first node that no other group can be played on. Each keeps
        every clip's first and last samples, so all their clips last as long. A skin is posed by its
        group's animation, the first of several clips' or its node's of one clip's, or with none an
        animation without channels on its node, which plays its mesh's clips.

        A node's frames are checked at its subtree's box as stored, in its own space, or for an
        empty one, as a camera's or a light's, a box the scene's size: a blend comes within
        --tolerance of that box's size, posed, of every corner. A fade comes within 2 of 255, and a
        visibility is held, as are a channel's values that only jump, in each of the group's clips:
        it is stepped (SR_3D_NODE_CHANNEL_STEPPED) and needs a key frame at each jump alone. A surface's, a camera's and a light's channels each have a tolerance of
        their own, for all of its values or for each.

        A surface's group whose nodes and their ancestors each play another's clips is played on a
        group added for it below the first of its nodes, as a node plays one group's clips alone."""
        animations = []
        animation_of = {}  # A node -> the animation that changes it.
        group_animation = {}  # A clip group of several clips -> the first of its animations.
        played_on = {}  # A node -> the clip group played on it, and its first animation there.
        if self.channel_nodes:
            # Each node's subtree's box in its own space, children before their parents.
            boxes = [info[2] for info in self.node_info]
            for i in range(len(self.node_info) - 1, 0, -1):
                parent, m, _ = self.node_info[i]
                if boxes[i] is None:
                    continue
                lo, hi = boxes[i]
                corners = [apply_matrix(m, [(lo, hi)[(k >> a) & 1][a] for a in range(3)]) for k in range(8)]
                box = ([min(p[a] for p in corners) for a in range(3)], [max(p[a] for p in corners) for a in range(3)])
                if boxes[parent] is not None:
                    box = ([min(box[0][a], boxes[parent][0][a]) for a in range(3)], [max(box[1][a], boxes[parent][1][a]) for a in range(3)])
                boxes[parent] = box
            scene_size = max(boxes[0][1][a] - boxes[0][0][a] for a in range(3)) if boxes[0] is not None else 0.0
            scene_size = scene_size or 1.0

            def nlerp(a, b, f):
                if sum(x * y for x, y in zip(a, b)) < 0.0:
                    b = tuple(-c for c in b)
                q = [x + (y - x) * f for x, y in zip(a, b)]
                length = math.sqrt(sum(c * c for c in q)) or 1.0
                return tuple(c / length for c in q)

            def kept_frames(entry, group):
                """The samples a node keeps, numbered across its group's clips: each clip's first
                and last, and between them those a blend of their neighbours doesn't reproduce."""
                node, _, samples, channels = entry
                times = [t for _, _, clip_times, _ in self.clip_groups[group] for t in clip_times]
                properties = {c["property"] for c in channels}
                always_held = ("SR_3D_NODE_CHANNEL_VISIBLE", "SR_3D_NODE_CHANNEL_PICKABLE")
                for c in channels:
                    # One that changes from clip to clip alone, as a pose does, isn't: it is blended
                    # as one clip blends into another.
                    at, runs = 0, []
                    for _, _, clip_times, _ in self.clip_groups[group]:
                        runs.append((clip_times, c["values"][at:at + len(clip_times)]))
                        at += len(clip_times)
                    c["stepped"] = (c["property"] not in always_held and all(stepped(*run) for run in runs)
                                    and any(v != values[0] for _, values in runs for v in values))
                held = [c["values"] for c in channels if c["stepped"] or c["property"] in always_held]
                blended = [(c["values"], c.get("tolerance", 2.0)) for c in channels if not c["stepped"] and ("tolerance" in c or c["property"] == "SR_3D_NODE_CHANNEL_FADE")]
                blended = [(values, t if isinstance(t, tuple) else (t,) * len(values[0])) for values, t in blended]
                moved = None
                if properties & {"SR_3D_NODE_CHANNEL_TRANSLATION", "SR_3D_NODE_CHANNEL_ROTATION", "SR_3D_NODE_CHANNEL_SCALE"}:
                    box = boxes[node] or ([-scene_size / 2.0] * 3, [scene_size / 2.0] * 3)
                    corners = [[(box[0], box[1])[(k >> a) & 1][a] for a in range(3)] for k in range(8)]
                    parts = [(tuple(c * self.scale for c in t), q, s) for t, q, s, _, _, _ in samples]
                    posed = [[apply_matrix(trs_matrix(*part), p) for p in corners] for part in parts]
                    size = max(max(max(p[a] for p in points) - min(p[a] for p in points) for a in range(3)) for points in posed)
                    steps = {c["property"] for c in channels if c["stepped"]}
                    blends = [f"SR_3D_NODE_CHANNEL_{name}" not in steps for name in ("TRANSLATION", "ROTATION", "SCALE")]
                    moved = (corners, parts, posed, (TOLERANCE * size) ** 2, blends)

                def reproduces(a, b, k):
                    f = (times[k] - times[a]) / (times[b] - times[a])
                    if any(values[k] != values[a] for values in held):
                        return False
                    if any(abs(x + (y - x) * f - z) > t for values, tolerances in blended for x, y, z, t in zip(values[a], values[b], values[k], tolerances)):
                        return False
                    if moved is not None:
                        corners, parts, posed, tolerance_squared, blends = moved
                        ft, fq, fs = (f if blend else 0.0 for blend in blends)
                        (ta, qa, sa), (tb, qb, sb) = parts[a], parts[b]
                        m = trs_matrix([x + (y - x) * ft for x, y in zip(ta, tb)], nlerp(qa, qb, fq), [x + (y - x) * fs for x, y in zip(sa, sb)])
                        for p, target in zip(corners, posed[k]):
                            q = apply_matrix(m, p)
                            if sum((q[c] - target[c]) ** 2 for c in range(3)) > tolerance_squared:
                                return False
                    return True

                kept, at = [], 0
                for _, _, clip_times, _ in self.clip_groups[group]:
                    kept += [at + k for k in keep_frames(len(clip_times), lambda a, b, k, at=at: reproduces(at + a, at + b, at + k))]
                    at += len(clip_times)
                return tuple(kept)

            def ancestors(node):
                chain = [node]
                while node:
                    node = self.node_info[node][0]
                    chain.append(node)
                return chain

            def free(node, group):
                """Whether a group can be played on a node: no other is, nor will be."""
                return played_on.get(node, (group,))[0] == group and moved_by.get(node, group) == group

            by_group = {}
            for entry in self.channel_nodes:
                by_group.setdefault(entry[1], []).append(entry)
            skins_of_group = {}
            for node, _, group in self.posed_skins:
                skins_of_group.setdefault(group, []).append(node)
            # The groups that nodes move by, each node's: where another's can't be played.
            moved_by = {entry[0]: entry[1] for entry in self.channel_nodes if entry[2] is not None}
            moved_by.update({node: group for node, _, group in self.posed_skins})
            moving = set(moved_by.values())
            for group in sorted(by_group, key=lambda group: (group not in moving, group)):
                entries = by_group[group]
                clips = self.clip_groups[group]
                groups = {}  # kept frames -> the nodes that keep them
                for entry in entries:
                    groups.setdefault(kept_frames(entry, group), []).append(entry)
                merged = merge_animations({k: [(node, samples, channels) for node, _, samples, channels in v] for k, v in groups.items()})
                play = None
                if len(clips) > 1:
                    # Played on the nodes' nearest common ancestor, that a caller finds it.
                    common = None
                    for node in [entry[0] for entry in entries] + skins_of_group.get(group, []):
                        common = ancestors(node) if common is None else [n for n in common if n in set(ancestors(node))]
                    # Not where another group's are or may be: a play there would switch both.
                    play = next((n for n in common if free(n, group)), None)
                    if play is None:
                        play = next((entry[0] for entry in entries if free(entry[0], group)), None)
                    if play is None:
                        play = self.add_player(entries[0][0])
                for kept, members in merged:
                    channels = [(node, c["property"] + (" | SR_3D_NODE_CHANNEL_STEPPED" if c["stepped"] else ""), c.get("submesh", 0)) for node, _, node_channels in members for c in node_channels]
                    frames, clip_list, at = [], [], 0
                    for _, _, clip_times, clip_loops in clips:
                        mine = [k - at for k in kept if at <= k < at + len(clip_times)]
                        clip_frames = [[v for _, _, node_channels in members for c in node_channels for v in c["values"][at + k]] for k in mine]
                        frame_times = [clip_times[k] for k in mine]
                        duration = None
                        if clip_loops and len(mine) > 1:
                            # A looping clip blends its last frame into its first, which it doesn't repeat.
                            duration = frame_times[-1]
                            clip_frames, frame_times = clip_frames[:-1], frame_times[:-1]
                        clip_list.append((len(frames), frame_times, duration))
                        frames += clip_frames
                        at += len(clip_times)
                    if len(frames) > 65535 or len(frames[0]) > 65535 or len(channels) > 65535:
                        raise M3GError("an animation of more than 65535 key frames, values or channels")
                    node = play
                    if node is None:
                        node = next((n for n in [member[0] for member in members] + ancestors(members[0][0]) if free(n, group)), None)
                    if node is None:
                        node = self.add_player(members[0][0])
                    played_on.setdefault(node, (group, len(animations)))
                    for member, samples, _ in members:
                        if samples is not None:
                            animation_of[member] = len(animations)
                    if len(clips) > 1:
                        group_animation.setdefault(group, len(animations))
                    animations.append((node, channels, frames, clip_list, [name for name, _, _, _ in clips]))
        for node, outer, group in self.posed_skins:
            # The skin is posed by its group's animation, or its node's channels' (the outer node's
            # where a shear split it), or else one of its own.
            if group in group_animation:
                index = group_animation[group]
            elif outer in animation_of:
                index = animation_of[outer]
            elif played_on.get(node, (None,))[0] == group:
                index = played_on[node][1]
            else:
                index = animation_of[node] = len(animations)
                animations.append((node, [], [], [], [name for name, _, _, _ in self.clip_groups[group]]))
            self.nodes[node] = self.nodes[node].replace(", .animation = @ANIMATION@", f", .animation = {index}" if index else "")
        return animations

    def add_player(self, parent):
        """The index of a group added below a node for an animation to be played on."""
        self.nodes.append(f"{{ .parent = {parent}, .kind = SR_3D_NODE_KIND_GROUP }},")
        self.node_info.append((parent, identity(), None))
        if len(self.nodes) > 65535:
            raise M3GError("more than 65535 nodes")
        return len(self.nodes) - 1

    def scene_header(self):
        upper, name = self.upper, self.name
        meshes = " ".join(f"X({n})" for n in self.mesh_names)
        sprites = " ".join(f"X({n})" for n in self.sprite_names)
        names = ", ".join(c_string(n) for n in self.node_names)
        if self.world is not None:
            listing = f"#define {upper}_SCENES(X) X({name})"
            declaration = f"extern const sr_3d_scene_t {name}_scene;"
            what = f"a scene, {name}_scene, whose environment holds"
        else:
            listing = f"#define {upper}_PREFABS(X) X({name})"
            declaration = f"extern const sr_3d_prefab_t {name}_prefab;"
            what = f"a prefab, {name}_prefab, which holds"
        declarations = "\n".join([f"extern const sr_3d_mesh_t {n}_mesh;" for n in self.mesh_names] +
                                 [f"extern const sr_3d_sprite_t {n}_sprite;" for n in self.sprite_names] + [declaration])
        tables = []
        prefab = [f".nodes = {name}_nodes", f".nodes_count = {len(self.nodes)}"]
        tables.append(f"static const sr_3d_node_t {name}_nodes[{len(self.nodes)}] =\n{{\n" + "\n".join("    " + n for n in self.nodes) + "\n};")
        if self.scene_meshes:
            tables.append(f"static const sr_3d_mesh_t* const {name}_meshes[{len(self.scene_meshes)}] =\n{{\n" +
                          "\n".join(f"    &{n}_mesh," for n in self.scene_meshes) + "\n};")
            prefab += [f".meshes = {name}_meshes", f".meshes_count = {len(self.scene_meshes)}"]
        if self.sprite_names:
            tables.append(f"static const sr_3d_sprite_t* const {name}_sprites[{len(self.sprite_names)}] =\n{{\n" +
                          "\n".join(f"    &{n}_sprite," for n in self.sprite_names) + "\n};")
            prefab += [f".sprites = {name}_sprites", f".sprites_count = {len(self.sprite_names)}"]
        if self.cameras:
            tables.append(f"static const sr_3d_node_camera_t {name}_cameras[{len(self.cameras)}] =\n{{\n" + "\n".join("    " + c for c in self.cameras) + "\n};")
            prefab += [f".cameras = {name}_cameras", f".cameras_count = {len(self.cameras)}"]
        if self.lights:
            tables.append(f"static const sr_3d_node_light_t {name}_lights[{len(self.lights)}] =\n{{\n" + "\n".join("    " + c for c in self.lights) + "\n};")
            prefab += [f".lights = {name}_lights", f".lights_count = {len(self.lights)}"]
        clip_names = []
        if self.animations:
            texts = []
            for i, (node, channels, frames, clip_list, names_of_clips) in enumerate(self.animations):
                clip_names += names_of_clips
                if not channels:
                    # It only poses a skin, and plays its mesh's clips.
                    texts.append(f"{{ .node = {node} }}")
                    continue
                a = f"{name}_animation{i}"
                tables.append(f"static const sr_3d_node_channel_t {a}_channels[{len(channels)}] =\n{{\n" +
                              "\n".join(f"    {{ .node = {n}, .property = {p}{f', .submesh = {submesh}' if submesh else ''} }}," for n, p, submesh in channels) + "\n};")
                tables.append(f"static const int32_t {a}_frames[{len(frames) * len(frames[0])}] =\n{{\n" +
                              "\n".join("    " + ", ".join(str(v) for v in frame) + "," for frame in frames) + "\n};")
                clip_texts = []
                for k, (first_frame, frame_times, duration) in enumerate(clip_list):
                    count = (clip_list[k + 1][0] if k + 1 < len(clip_list) else len(frames)) - first_frame
                    entries = [fixed(t / 1000.0) for t in frame_times] + ([fixed(duration / 1000.0)] if duration is not None else [])
                    tables.append(f"static const sr_fixed_t {a}_clip{k}_frame_times[{len(entries)}] =\n{{\n" +
                                  "\n".join("    " + ", ".join(fixed_text(e) for e in entries[j:j + 4]) + "," for j in range(0, len(entries), 4)) + "\n};")
                    clip_texts.append(f"    {{ .frame_times = {a}_clip{k}_frame_times, .first_frame = {first_frame}, .frames_count = {count}, "
                                      f".loops = {'true' if duration is not None else 'false'} }}, // {names_of_clips[k]}")
                tables.append(f"static const sr_3d_animation_clip_t {a}_clips[{len(clip_list)}] =\n{{\n" + "\n".join(clip_texts) + "\n};")
                texts.append(f"{{ .channels = {a}_channels, .frames = {a}_frames, .clips = {a}_clips, .channels_count = {len(channels)}, "
                             f".values_count = {len(frames[0])}, .frames_count = {len(frames)}, .clips_count = {len(clip_list)}, .node = {node} }}")
            tables.append(f"static const sr_3d_prefab_animation_t {name}_animations[{len(texts)}] =\n{{\n" +
                          "\n".join(f"    {t}," for t in texts) + "\n};")
            prefab += [f".animations = {name}_animations", f".animations_count = {len(texts)}"]
        prefab_text = "{ " + ", ".join(prefab) + " };"
        if self.world is not None:
            tables.append(f"static const sr_3d_prefab_t {name}_environment = {prefab_text}")
            scene = [f".environment = &{name}_environment"]
            if self.background_image is not None:
                scene.append(f".background_image = &{self.background_image}")
            if self.fog_text is not None:
                tables.append(f"static const sr_3d_fog_t {name}_fog = {self.fog_text};")
                scene.append(f".fog = &{name}_fog")
            if self.camera_node:
                scene.append(f".camera = {self.camera_node}")
            scene.append(f".clear = {self.clear}")
            scene.append(".background_color = { " + ", ".join(str(c) for c in self.background_color) + " }")
            tables.append(f"const sr_3d_scene_t {name}_scene = {{ " + ", ".join(scene) + " };")
        else:
            tables.append(f"const sr_3d_prefab_t {name}_prefab = {prefab_text}")
        names_line = f"#define {upper}_NODE_NAMES {names}" if names else "// None: no node has one."
        animated = ""
        if self.animations:
            kind = "SCENE" if self.world is not None else "PREFAB"
            animated = ("\n// Its animations play their first clips from instantiating. Each clip is one of the file's\n"
                        "// AnimationControllers, or those that play together; <NAME>_" + kind + "_CLIP_NAMES names them, one\n"
                        "// animation after another, for make_pack.py's clip indices.\n"
                        f"#define {upper}_{kind}_CLIP_NAMES " + ", ".join(c_string(n.encode("latin-1")) for n in clip_names))
        return f"""#ifndef {upper}_H_
#define {upper}_H_

#include "sr_3d.h"
#include "sr_3d_scene.h"

#ifdef  __cplusplus
extern "C" {{
#endif

// {os.path.basename(self.path)}, as tools/assets/m3g_to_header.py converts it: {what} its node tree,
// each mesh in its node's space and each sprite placed by its node. Each X(<mesh>) is <mesh>_mesh,
// and each X(<sprite>) <sprite>_sprite.{animated}
#define {upper}_MESHES(X) {meshes}
#define {upper}_SPRITES(X) {sprites}
{listing}

// The names whose sr_assets_hash() the nodes' ids are: M3G's userIDs, named by the authoring
// tool's table, or id<userID> where it has none.
{names_line}

{declarations}

#ifdef  __cplusplus
}}
#endif

#endif // {upper}_H_

// Compiled once in the file that defines {upper}_IMPLEMENTATION,
// however many of its includes reach this header.
#if defined({upper}_IMPLEMENTATION) && !defined({upper}_IMPLEMENTED_)
#define {upper}_IMPLEMENTED_

#define {upper}_Q(f) ((int32_t)((f) * SR_3D_QUATERNION_ONE))

{chr(10).join(self.texture_text)}

{chr(10).join(self.material_text)}

{chr(10).join(self.sheet_text)}

{(chr(10) + chr(10)).join(self.mesh_text + self.sprite_text)}

{(chr(10) + chr(10)).join(tables)}

#undef {upper}_Q

#endif // {upper}_IMPLEMENTATION
"""

    def header(self):
        upper = self.name.upper()
        meshes = " ".join(f"X({n})" for n in self.mesh_names)
        sprites = " ".join(f"X({n})" for n in self.sprite_names)
        declarations = "\n".join([f"extern const sr_3d_mesh_t {n}_mesh;" for n in self.mesh_names] +
                                 [f"extern const sr_3d_sprite_t {n}_sprite;" for n in self.sprite_names])
        return f"""#ifndef {upper}_H_
#define {upper}_H_

#include "sr_3d.h"

#ifdef  __cplusplus
extern "C" {{
#endif

// The meshes of {os.path.basename(self.path)}, as tools/assets/m3g_to_header.py converts it: each
// X(<mesh>) is <mesh>_mesh. An animated mesh has a skin and one clip, which plays the scene from
// its start: play every mesh's clip at the same time to keep them in step.
#define {upper}_MESHES(X) {meshes}

// Its sprites: each X(<sprite>) is <sprite>_sprite, in the order M3G draws them: by layer, those
// that blend after those that don't in each. Nothing places them yet.
#define {upper}_SPRITES(X) {sprites}

{declarations}

#ifdef  __cplusplus
}}
#endif

#endif // {upper}_H_

// Compiled once in the file that defines {upper}_IMPLEMENTATION,
// however many of its includes reach this header.
#if defined({upper}_IMPLEMENTATION) && !defined({upper}_IMPLEMENTED_)
#define {upper}_IMPLEMENTED_

{chr(10).join(self.texture_text)}

{chr(10).join(self.material_text)}

{chr(10).join(self.sheet_text)}

{(chr(10) + chr(10)).join(self.mesh_text + self.sprite_text)}

#endif // {upper}_IMPLEMENTATION
"""


def main():
    args = sys.argv[1:]
    out = "."
    scale = 1.0
    flatten = False
    fold = False
    files = []
    while args:
        a = args.pop(0)
        if a == "--flatten":
            flatten = True
        elif a == "--fold":
            fold = True
        elif a == "--out":
            out = args.pop(0)
        elif a == "--scale":
            scale = float(args.pop(0))
        elif a == "--tolerance":
            global TOLERANCE
            TOLERANCE = float(args.pop(0))
        elif a in ("-h", "--help"):
            sys.exit(__doc__)
        else:
            files.append(a)
    if not files:
        sys.exit(__doc__)
    os.makedirs(out, exist_ok=True)
    failed = 0
    for path in files:
        notes = {}

        def warn(message):
            notes[message] = notes.get(message, 0) + 1

        try:
            converter = Converter(path, warn)
            if flatten:
                converter.convert(scale)
            else:
                converter.convert_scene(scale, fold)
        except (OSError, M3GError, struct.error, zlib.error, KeyError, ValueError) as e:
            print(f"{path}: not converted: {e}", file=sys.stderr)
            failed += 1
            continue
        target = os.path.join(out, converter.name + ".h")
        with open(target, "w") as f:
            f.write(converter.header() if flatten else converter.scene_header())
        summary = f"{len(converter.mesh_names)} meshes, {len(converter.sprite_names)} sprites, {len(converter.textures)} textures, {len(converter.materials)} materials"
        if not flatten:
            summary = (f"{'a scene' if converter.world is not None else 'a prefab'} of {len(converter.nodes)} nodes "
                       f"({converter.folded} groups folded, {converter.sheared} split for shear), {len(converter.cameras)} cameras, {len(converter.lights)} lights, " + summary)
            if converter.animations:
                values = sum(len(frames) * len(frames[0]) for _, _, frames, _, _ in converter.animations if frames)
                clips = sum(len(group) for group in converter.clip_groups)
                summary += (f", {clips} clips in {len(converter.clip_groups)} groups, {len(converter.animations)} animations of {len({entry[0] for entry in converter.channel_nodes})} nodes' channels, "
                            f"{values} key frame values, {len(converter.posed_skins)} skins posed by animations")
        print(f"{target}: {summary}")
        for message, count in sorted(notes.items()):
            print(f"    {message}" + (f" ({count}x)" if count > 1 else ""))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    # Each line as it comes, into a pipe or a file too, for whoever follows the output.
    sys.stdout.reconfigure(line_buffering=True)
    main()
