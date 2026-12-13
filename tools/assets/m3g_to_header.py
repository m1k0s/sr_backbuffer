#!/usr/bin/env python3
"""Converts M3G (JSR 184) files to mesh headers, which tools/assets/make_pack.py packs.

    tools/assets/m3g_to_header.py [--ambient R,G,B] [--scale S] [--out FOLDER] FILE.m3g...
    tools/assets/m3g_to_header.py --out build/m3g ~/content/sphere.m3g
    tools/assets/make_pack.py SPHERE build/m3g/sphere.srpack build/m3g/sphere_assets.h build/m3g/sphere.h

Each FILE.m3g becomes <name>.h, <name> its file name as an identifier in lower case. The scene
is flattened: every Mesh the file's root objects reach, rendering enabled, becomes an sr_3d mesh
in the root's space, its nodes' transforms baked into its positions and normals. The header lists
them in <NAME>_MESHES(X), X(<mesh>) each, and declares const sr_3d_mesh_t* <mesh>_mesh(void) for
each, defined where <NAME>_IMPLEMENTATION is. A mesh is named <name>_id<userID> when its userID
is non-zero and no other mesh's, else <name>_n<its object index>. Meshes share the file's
textures and materials, so a pack holds each once.

Kept: positions, normals, the first texture unit's coordinates (with its texture transform),
vertex and default colours, triangle strips, materials, culling, shading, perspective correction,
depth test, depth write, colour write, depth offset and textures (repeat or clamp; modulate or
replace). A Material's ambient term takes the scene's ambient lights (or --ambient) and its
emissive colour, which a texture or vertex colours then multiply, as sr_3d lights them.

Approximated or dropped, each said once a file: alpha blending (drawn opaque; a texture's alpha
under the threshold becomes the chroma key, which sr_3d doesn't yet test on meshes), the decal,
blend and add texture functions (modulate), further texture units, skins and morph targets (the
mesh at rest), animation, fog, cameras, lights other than ambient, backgrounds and sprites.
A node scaled to nothing, as content hides one until an animation shows it, is skipped.

--scale multiplies every position, for a scene too large for 16-bit positions (2^16 steps
across each mesh). --ambient sets the ambient light in place of the file's ambient lights.

Python's standard library only. External references are followed: M3G files (their first root
object) and 8-bit PNGs.
"""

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
LIGHT_AMBIENT = 128

FIXED_ONE = 4096  # 1 << SR_FIXED_SHIFT
TEXCOORD_MAX_TEXELS = 1 << 19


class M3GError(Exception):
    pass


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
    return [sum(a[r * 4 + k] * b[k * 4 + c] for k in range(4)) for r in range(4) for c in range(4)]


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
    o["refs"] = r.array("I")  # Animation tracks: only kept so that root objects can be found.
    for _ in range(r.one("I")):
        r.one("I")
        r.bytes(r.one("I"))


def read_transformable(r, o):
    read_object3d(r, o)
    m = identity()
    if r.one("B"):
        t = r.floats(3)
        s = r.floats(3)
        angle = r.one("f")
        axis = r.floats(3)
        translate = identity()
        translate[3], translate[7], translate[11] = t
        scale = identity()
        scale[0], scale[5], scale[10] = s
        m = multiply(multiply(translate, rotation(angle, axis)), scale)
    if r.one("B"):
        m = multiply(m, r.floats(16))
    o["transform"] = m


def read_node(r, o):
    read_transformable(r, o)
    o["rendering"], _, o["alpha_factor"], o["scope"] = r.take("BBBI")
    if r.one("B"):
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
    elif kind == LIGHT:
        read_node(r, o)
        r.take("fff")
        o["color"] = r.take("BBB")
        o["mode"] = r.one("B")
        o["intensity"] = r.one("f")
    elif kind == MESH:
        read_mesh(r, o)
    elif kind == SKINNED_MESH:
        read_mesh(r, o)
        o["skeleton"] = r.one("I")
        o["refs"].append(o["skeleton"])
        for _ in range(r.one("I")):
            o["refs"].append(r.take("IIIi")[0])
    elif kind == MORPHING_MESH:
        read_mesh(r, o)
        for _ in range(r.one("I")):
            o["refs"].append(r.take("If")[0])
    elif kind == SPRITE3D:
        read_node(r, o)
        o["refs"] += list(r.take("II"))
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
        o["refs"] += list(r.take("II"))
    elif kind in (ANIMATION_CONTROLLER, KEYFRAME_SEQUENCE, FOG, BACKGROUND):
        read_object3d(r, o)
        if kind == BACKGROUND:
            r.take("BBBB")
            o["refs"].append(r.one("I"))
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


def walk(objects, index, parent, out, warn, seen):
    """Every Mesh reachable from objects[index] that renders: (mesh, its file's objects, root-space transform)."""
    o = get(objects, index)
    if o is None or id(o) in seen:
        return
    seen.add(id(o))
    if "external" in o:
        objects = o["external"]
    kind = o["kind"]
    if kind not in (GROUP, WORLD, MESH, SKINNED_MESH, MORPHING_MESH, SPRITE3D) or not o["rendering"]:
        return
    world = multiply(parent, o["transform"])
    if kind in (GROUP, WORLD):
        for child in o["children"]:
            walk(objects, child, world, out, warn, seen)
    elif kind in (MESH, SKINNED_MESH, MORPHING_MESH):
        if kind == SKINNED_MESH:
            warn("skinned meshes are drawn at rest, without their skin")
            walk(objects, o["skeleton"], world, out, warn, seen)
        elif kind == MORPHING_MESH:
            warn("morphing meshes are drawn as their base mesh")
        out.append((o, objects, world))
    else:
        warn("sprites skipped")


def ambient_light(objects):
    """The sum of the file's ambient lights, each channel 0 to 1: what lit materials' ambient takes."""
    total = [0.0, 0.0, 0.0]
    for o in objects[1:]:
        if o is not None and o["kind"] == LIGHT and o["mode"] == LIGHT_AMBIENT and o.get("rendering", 1):
            for c in range(3):
                total[c] += o["color"][c] / 255.0 * o["intensity"]
    return [min(max(c, 0.0), 1.0) for c in total]


# --- Conversion -----------------------------------------------------------------------------

def identifier(name):
    name = re.sub(r"[^0-9A-Za-z]", "_", name).lower()
    return "m" + name if name[:1].isdigit() else name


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


def store_positions(points):
    """As MeshExporter.cs's StorePositions: the smallest power-of-two range, a centre on its steps."""
    lo = [min(p[a] for p in points) for a in range(3)]
    hi = [max(p[a] for p in points) for a in range(3)]
    for n in range(-16, 16):
        step = 2.0 ** (n - 15)
        grid = max(step, 1.0 / FIXED_ONE)
        center = [round((lo[a] + hi[a]) / 2.0 / grid) * grid for a in range(3)]
        if all(hi[a] - center[a] <= 32767 * step and center[a] - lo[a] <= 32768 * step for a in range(3)):
            values = [[int(math.floor((p[a] - center[a]) / step + 0.5)) for a in range(3)] for p in points]
            extents = [max(int(math.ceil(abs(v[a] * step * FIXED_ONE))) for v in values) for a in range(3)]
            return n, [int(round(c * FIXED_ONE)) for c in center], values, extents
    raise M3GError("a mesh reaches too far for 16-bit positions: try --scale")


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


class Converter:
    def __init__(self, path, ambient, warn):
        self.path = path
        self.name = identifier(os.path.splitext(os.path.basename(path))[0])
        self.warn = warn
        self.objects = read_m3g(path, warn)
        self.ambient = ambient if ambient is not None else ambient_light(self.objects)
        self.textures = {}   # (id(image), keyed threshold, tint) -> (C name, width, height)
        self.texture_text = []
        self.materials = {}  # key -> C name
        self.material_text = []
        self.mesh_text = []
        self.mesh_names = []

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

    def texture(self, image, threshold, tint):
        """A texture's C name: the image, its alpha under threshold (0 for none) keyed, times tint."""
        key = (id(image), threshold, tint)
        if key in self.textures:
            return self.textures[key]
        name = f"{self.name}_texture{len(self.textures)}"
        w, h = image["width"], image["height"]
        texels = self.image_rgba(image)
        keyed = False
        # The texels as sr_pixel() makes them in each pixel format, written out: a macro a texel
        # runs clang out of source locations in the largest files.
        xrgb, rgb565 = [], []
        for r, g, b, a in texels:
            if tint != (255, 255, 255):
                r, g, b = (r * tint[0] + 127) // 255, (g * tint[1] + 127) // 255, (b * tint[2] + 127) // 255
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
        self.textures[key] = (name, w, h)
        return self.textures[key]

    # Materials.

    def material(self, objects, appearance, textured, vertex_colored):
        """A submesh's material: (C name or None to skip, mesh colour mode, its texture's size or None).

        The mode says what colours the submesh's triangles: "vertex" for the mesh's vertex or default
        colours, or an (r, g, b) a lit material's triangles take in their place.
        """
        if appearance is None:
            return None, "vertex", None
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
        if get(objects, appearance["fog"]) is not None:
            self.warn("fog dropped")

        blending = compositing["blending"] if compositing else BLEND_REPLACE
        threshold = compositing["alpha_threshold"] if compositing else 0
        if blending in (BLEND_ALPHA, BLEND_ALPHA_ADD, BLEND_MODULATE, BLEND_MODULATE_X2):
            self.warn("alpha and other blending drawn opaque, a texture's alpha keyed")
            threshold = threshold or 128

        flags = []
        if compositing:
            if not compositing["depth_test"]:
                flags.append("SR_3D_DEPTH_TEST_OFF")
            if not compositing["depth_write"]:
                flags.append("SR_3D_DEPTH_WRITE_OFF")
            if not compositing["color_write"]:
                flags.append("SR_3D_COLOR_WRITE_OFF")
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

        # Lighting: colour = (ambient + N.L * diffuse * light) * mesh colour (* texel), where M3G's
        # is emissive + ambient * ambient light + N.L * diffuse * light, and its vertex colours take
        # the place of ambient and diffuse only with colour tracking.
        tint = (255, 255, 255)
        a = self.ambient
        if material is None:
            # Unlit: the vertex colour, times the texel. sr_3d lights a textured material, so the
            # texel replaces the colour instead: exact for white, or a default colour baked in.
            ambient, diffuse, specular, shininess = (1.0, 1.0, 1.0), (0.0, 0.0, 0.0), (0.0, 0.0, 0.0), 0.0
            mode = "vertex"
            if texture is not None and blend == "SR_3D_TEXTURE_MODULATE":
                blend = "SR_3D_TEXTURE_REPLACE"
                if vertex_colored == "vertex":
                    self.warn("unlit vertex colours on a texture dropped")
                elif vertex_colored != (255, 255, 255):
                    tint = vertex_colored
        else:
            m_ambient = [c / 255.0 for c in material["ambient"]]
            m_diffuse = [c / 255.0 for c in material["diffuse"][:3]]
            emissive = [c / 255.0 for c in material["emissive"]]
            specular = tuple(c / 255.0 for c in material["specular"])
            shininess = material["shininess"]
            if material["tracking"]:
                ambient, diffuse, mode = tuple(a[c] + emissive[c] for c in range(3)), (1.0, 1.0, 1.0), "vertex"
            elif texture is None:
                ambient = tuple(m_ambient[c] * a[c] + emissive[c] for c in range(3))
                diffuse, mode = tuple(m_diffuse), (255, 255, 255)
            else:
                # A textured material's diffuse is white: the mesh colour carries M3G's diffuse.
                ambient = tuple((m_ambient[c] * a[c] + emissive[c]) / m_diffuse[c] if m_diffuse[c] > 0 else 0.0 for c in range(3))
                diffuse, mode = (1.0, 1.0, 1.0), tuple(material["diffuse"][:3])
            ambient = tuple(min(c, 8.0) for c in ambient)

        size = None
        texture_name = "NULL"
        wrap = "0"
        if texture is not None:
            image = get(objects, texture["image"])
            alpha = image["format"] in (IMAGE_ALPHA, IMAGE_LUMINANCE_ALPHA, IMAGE_RGBA)
            name, w, h = self.texture(image, threshold if alpha else 0, tint)
            texture_name, size = "&" + name, (w, h)
            repeat = []
            if texture["wrap_s"] == WRAP_REPEAT:
                repeat.append("SR_3D_TEXTURE_REPEAT_U")
            if texture["wrap_t"] == WRAP_REPEAT:
                repeat.append("SR_3D_TEXTURE_REPEAT_V")
            wrap = " | ".join(repeat) or "0"

        fields = (
            "    .ambient = { " + ", ".join(fixed_text(fixed(c)) for c in ambient) + " },",
            "    .diffuse = { " + ", ".join(fixed_text(fixed(c)) for c in diffuse) + " },",
            "    .specular = { " + ", ".join(fixed_text(fixed(c)) for c in specular) + " },",
            f"    .shininess = {fixed_text(fixed(min(max(shininess, 0.0), 128.0)))},",
            "    .alpha = SR_FIXED_1,",
            f"    .diffuse_map = {texture_name},",
            f"    .compositing = {' | '.join(flags) or '0'},",
            f"    .texture_blend = {blend},",
            f"    .texture_wrap = {wrap},",
            f"    .shading = {'SR_3D_SHADE_FLAT' if flat else 'SR_3D_SHADE_SMOOTH'},",
            "    .culling = " + {CULL_BACK: "SR_3D_CULL_BACK", CULL_FRONT: "SR_3D_CULL_FRONT"}.get(culling, "SR_3D_CULL_NONE") + ",",
            f"    .perspective = {'SR_3D_PERSPECTIVE_CORRECT' if perspective else 'SR_3D_PERSPECTIVE_AFFINE'},",
            f"    .depth_offset_factor = {fixed_text(offset[0])},",
            f"    .depth_offset_units = {fixed_text(offset[1])},",
        )
        if fields not in self.materials:
            name = f"{self.name}_material{len(self.materials)}"
            self.materials[fields] = name
            self.material_text.append(f"static const sr_3d_material_t {name} = {{\n" + "\n".join(fields) + "\n};")
        return self.materials[fields], mode, size

    # Meshes.

    def vertex_array(self, objects, index):
        array = get(objects, index)
        if array is None:
            return None
        n = array["components"]
        v = array["values"]
        return [v[i * n:(i + 1) * n] for i in range(array["vertices"])], array["component_size"]

    def convert_mesh(self, mesh, objects, world, mesh_name):
        vb = get(objects, mesh["vertex_buffer"])
        if vb is None or get(objects, vb["positions"]) is None:
            self.warn("a mesh without positions skipped")
            return False
        positions, _ = self.vertex_array(objects, vb["positions"])
        normals_array = self.vertex_array(objects, vb["normals"])
        colors_array = self.vertex_array(objects, vb["colors"])
        texcoords = None
        texcoord_bias = texcoord_scale = None
        if vb["texcoords"]:
            texcoords_array = self.vertex_array(objects, vb["texcoords"][0][0])
            if texcoords_array is not None:
                texcoords = texcoords_array[0]
                texcoord_bias, texcoord_scale = vb["texcoords"][0][1], vb["texcoords"][0][2]

        default_color = tuple(vb["default_color"])
        if colors_array is not None:
            colors = [tuple(c[:3]) + ((c[3],) if len(c) > 3 else (255,)) for c in colors_array[0]]
            colors = [tuple(v & 255 for v in c) for c in colors]
        else:
            colors = None

        normals_m, det = normal_matrix(world)
        if normals_m is None:
            # Scaled to nothing, as content hides a node until an animation shows it.
            self.warn("meshes scaled to nothing skipped")
            return False
        flip_all = det < 0

        # Each submesh: its material and the strips it keeps, remapped onto the vertices used.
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
            material, mode, size = self.material(objects, appearance, texcoords is not None, mode_hint)
            texture = None
            if size is not None:
                texture = get(objects, appearance["textures"][0])
            transform = texture["transform"] if texture is not None and texture["transform"] != identity() else None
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
            submeshes.append((material, mode, size, out_strips))
        if not submeshes or len(vertices) == 0:
            return False
        if len(vertices) > 65535:
            raise M3GError("a mesh with more than 65535 vertices")

        scale, bias = vb["position_scale"], vb["position_bias"]
        points = []
        for i, _ in vertices:
            p = positions[i]
            points.append(transform_point(world, [scale * p[a] + bias[a] for a in range(3)]))
        range_log2, center, stored, extents = store_positions(points)

        normals = None
        lit_smooth = True
        if normals_array is not None and normals_m is not None:
            values, size = normals_array
            half = 127.5 if size == 1 else 32767.5
            normals = []
            for i, _ in vertices:
                n = [(2 * c + 1) / (2 * half) for c in values[i]]
                n = [sum(normals_m[r * 3 + k] * n[k] for k in range(3)) for r in range(3)]
                length = math.sqrt(sum(c * c for c in n)) or 1.0
                normals.append([max(-127, min(127, int(math.floor(c / length * 127.0 + 0.5)))) for c in n])
        elif any(m is not None for m, _, _, _ in submeshes):
            lit_smooth = False

        uvs = None
        uv_scale = FIXED_ONE
        if texcoords is not None and any(size is not None for _, _, size, _ in submeshes):
            raw = []
            for i, transform in vertices:
                t = texcoords[i]
                s = texcoord_scale * t[0] + texcoord_bias[0]
                u = texcoord_scale * t[1] + texcoord_bias[1] if len(t) > 1 else 0.0
                if transform is not None:
                    r = texcoord_scale * t[2] + texcoord_bias[2] if len(t) > 2 else 0.0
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
            widest = max(max(s) for _, _, s, _ in submeshes if s is not None)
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
        for _, mode, _, _ in submeshes:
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
        lines = [f"const sr_3d_mesh_t* {name}_mesh(void)", "{"]
        lines.append("    static const int16_t positions[] PROGMEM = {")
        lines += [f"        {v[0]}, {v[1]}, {v[2]}," for v in stored]
        lines.append("    };")
        if normals is not None:
            lines.append("    static const int8_t normals[] PROGMEM = {")
            lines += [f"        {n[0]}, {n[1]}, {n[2]}," for n in normals]
            lines.append("    };")
        if uvs is not None:
            lines.append("    static const uint16_t texcoords0[] PROGMEM = {")
            lines += [f"        {t[0]}, {t[1]}," for t in uvs]
            lines.append("    };")
        if palette:
            lines.append("    static const uint8_t colors[] PROGMEM = {")
            lines += [f"        {c[0]}, {c[1]}, {c[2]}, {c[3]}," for c in palette]
            lines.append("    };")
        if vertex_colors is not None:
            lines.append("    static const uint8_t vertex_colors[] PROGMEM = {")
            lines += ["        " + ", ".join(str(v) for v in vertex_colors[k:k + 32]) + "," for k in range(0, len(vertex_colors), 32)]
            lines.append("    };")
        submesh_lines = []
        part = 0
        for material, mode, _, strips in submeshes:
            if not lit_smooth and material is not None:
                material = self.flat_material(material)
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
                lines.append(f"    static const uint16_t strips{part}[] PROGMEM = {{")
                lines += ["        " + ", ".join(str(v) for v in indices[k:k + 16]) + "," for k in range(0, len(indices), 16)]
                lines.append("    };")
                lines.append(f"    static const uint16_t strip_lengths{part}[] PROGMEM = {{")
                lengths = [len(s) for s in group]
                lines += ["        " + ", ".join(str(v) for v in lengths[k:k + 16]) + "," for k in range(0, len(lengths), 16)]
                lines.append("    };")
                entry = [
                    f"            .strips = strips{part}, .strips_count = {len(indices)},",
                    f"            .strip_lengths = strip_lengths{part}, .strip_lengths_count = {len(lengths)},",
                ]
                if mode != "vertex" and mode in fixed_colors:
                    triangles = len(indices) - 2 * len(lengths)
                    lines.append(f"    static const uint8_t triangle_colors{part}[{triangles}] PROGMEM = {{")
                    value = fixed_colors[mode]
                    lines += ["        " + ", ".join([str(value)] * min(32, triangles - k)) + "," for k in range(0, triangles, 32)]
                    lines.append("    };")
                    entry.append(f"            .triangle_colors = triangle_colors{part},")
                entry.append(f"            .material = {'&' + material if material else 'NULL'},")
                submesh_lines.append("        {\n" + "\n".join(entry) + "\n        },")
                part += 1
        lines.append("    static const sr_3d_submesh_t submeshes[] PROGMEM = {")
        lines += submesh_lines
        lines.append("    };")
        lines.append(f"    static const sr_3d_mesh_t mesh PROGMEM = {{")
        lines.append(f"        .positions = positions, .vertices_count = {len(vertices)},")
        lines.append(f"        .positions_range_log2 = {range_log2}, .positions_center = {{ {', '.join(fixed_text(c) for c in center)} }},")
        lines.append(f"        .positions_extents = {{ {', '.join(fixed_text(e) for e in extents)} }},")
        if normals is not None:
            lines.append("        .normals = normals,")
        if uvs is not None:
            lines.append("        .texcoords0 = texcoords0,")
            lines.append(f"        .texcoords0_scale = {fixed_text(uv_scale)},")
        if palette:
            lines.append(f"        .colors = colors, .colors_count = {len(palette)},")
        if vertex_colors is not None:
            lines.append("        .vertex_colors = vertex_colors,")
        lines.append(f"        .color = {{ {', '.join(str(c) for c in default_color)} }},")
        lines.append(f"        .submeshes = submeshes, .submeshes_count = {part},")
        lines.append("    };")
        lines.append("    return &mesh;")
        lines.append("}")
        self.mesh_text.append("\n".join(lines))
        self.mesh_names.append(name)
        return True

    def flat_material(self, material):
        """The same material shaded flat: a mesh without normals can't be lit smooth."""
        self.warn("meshes without normals shaded flat")
        for fields, name in list(self.materials.items()):
            if name == material:
                flat = tuple(f.replace("SR_3D_SHADE_SMOOTH", "SR_3D_SHADE_FLAT") for f in fields)
                if flat not in self.materials:
                    new = f"{self.name}_material{len(self.materials)}"
                    self.materials[flat] = new
                    self.material_text.append(f"static const sr_3d_material_t {new} = {{\n" + "\n".join(flat) + "\n};")
                return self.materials[flat]
        return material

    def convert(self, scale=1.0):
        """Flattens the file's meshes, every position times scale."""
        meshes = []
        seen = set()
        top = identity()
        top[0] = top[5] = top[10] = scale
        for root in root_indices(self.objects):
            walk(self.objects, root, top, meshes, self.warn, seen)
        dropped = {CAMERA: "cameras dropped", BACKGROUND: "backgrounds dropped",
                   ANIMATION_TRACK: "animation dropped: the scene is as stored"}
        for o in self.objects[1:]:
            if o is None:
                continue
            if o["kind"] in dropped:
                self.warn(dropped[o["kind"]])
            elif o["kind"] == LIGHT and o["mode"] != LIGHT_AMBIENT:
                self.warn("lights other than ambient dropped")
        ids = {}
        for mesh, _, _ in meshes:
            ids[mesh["user_id"]] = ids.get(mesh["user_id"], 0) + 1
        for mesh, objects, world in meshes:
            index = next((i for i, o in enumerate(objects) if o is mesh), 0)
            uid = mesh["user_id"]
            mesh_name = f"id{uid}" if uid and ids[uid] == 1 else f"n{index}"
            if objects is not self.objects:
                mesh_name = f"x{len(self.mesh_names)}_{mesh_name}"
            self.convert_mesh(mesh, objects, world, mesh_name)
        if not self.mesh_names:
            raise M3GError("no meshes to draw")

    def header(self):
        upper = self.name.upper()
        meshes = " ".join(f"X({n})" for n in self.mesh_names)
        declarations = "\n".join(f"const sr_3d_mesh_t* {n}_mesh(void);" for n in self.mesh_names)
        return f"""#ifndef {upper}_H_
#define {upper}_H_

#include "sr_3d.h"

#ifdef  __cplusplus
extern "C" {{
#endif

// The meshes of {os.path.basename(self.path)}, as tools/assets/m3g_to_header.py converts it: each
// X(<mesh>), whose <mesh>_mesh() returns it.
#define {upper}_MESHES(X) {meshes}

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

{(chr(10) + chr(10)).join(self.mesh_text)}

#endif // {upper}_IMPLEMENTATION
"""


def main():
    args = sys.argv[1:]
    out = "."
    ambient = None
    scale = 1.0
    files = []
    while args:
        a = args.pop(0)
        if a == "--out":
            out = args.pop(0)
        elif a == "--scale":
            scale = float(args.pop(0))
        elif a == "--ambient":
            ambient = [float(v) for v in args.pop(0).split(",")]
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
            converter = Converter(path, ambient, warn)
            converter.convert(scale)
        except (OSError, M3GError, struct.error, zlib.error, KeyError, ValueError) as e:
            print(f"{path}: not converted: {e}", file=sys.stderr)
            failed += 1
            continue
        target = os.path.join(out, converter.name + ".h")
        with open(target, "w") as f:
            f.write(converter.header())
        print(f"{target}: {len(converter.mesh_names)} meshes, {len(converter.textures)} textures, {len(converter.materials)} materials")
        for message, count in sorted(notes.items()):
            print(f"    {message}" + (f" ({count}x)" if count > 1 else ""))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
