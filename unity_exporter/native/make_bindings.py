#!/usr/bin/env python3
"""Makes the C# bindings of the library's whole public API, from clang's syntax tree of its headers:

  unity_exporter/native/make_bindings.py            writes what has changed
  unity_exporter/native/make_bindings.py --check    fails if any file is out of date

It writes package/Runtime/Generated/:

  Native.cs    SR.Native: every function under its C name, with pointers; the structs that only it and
               the objects use; and the constants that no enum has
  Types.cs     the structs and enums that callers use, laid out as C's
  Methods.cs   the methods of those structs and of the objects (SR.Backbuffer), which need no unsafe

and native/generated/, which Unity doesn't compile:

  exports.c    the C functions that Native.cs calls (sr_unity.h says what they add)
  Layouts.cs   every struct's size and offsets in C#, for BindingsCheck.cs to compare with C's

The version in package/package.json is the library's, SR_BACKBUFFER_VERSION, which it writes there too.

Each is for both pixel formats of the bindings, SR_PIXEL_XRGB8888 and, where that is defined,
SR_PIXEL_RGB565: the headers are read in each, and what differs is between #if and #endif.

The rules are below, as tables where a rule has exceptions, and each names what it is about in C. A
declaration that no rule covers is an error, not left out: say in a table what becomes of it. What
the rules go by in the headers' docs is @param[out], @param[in,out] and whether a pointer's text
says NULL, so a wrong method is often a parameter documented wrongly.

The methods written by hand (HAND) are in package/Runtime/, where each must call its function."""
import concurrent.futures, itertools, json, os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
RUNTIME = os.path.join(REPO, "unity_exporter", "package", "Runtime")
MANIFEST = os.path.join(REPO, "unity_exporter", "package", "package.json")
HEADERS = ["lib/backbuffer/sr_backbuffer.h", "lib/sr_3d/sr_3d.h", "lib/sr_3d_scene/sr_3d_scene.h", "lib/sr_assets/sr_assets.h",
           "unity_exporter/native/sr_unity.h"]
# Without what the headers declare for some processors alone: sr_probe_ticks().
FLAGS = ["-std=gnu99", "-DSR_ASSETS_WRITER=1", "-DSR_PROBE_TICKS()=0"]

# ---------------------------------------------------------------------------------------
# The rules

# Objects: what the library makes and destroys. C# holds a pointer to one in a struct.
OBJECTS = {"sr_backbuffer_t": "Backbuffer", "sr_3d_z_buffer_t": "ZBuffer", "sr_3d_world_t": "World", "sr_3d_particles_t": "Particles",
           "sr_3d_triangle_list_t": "TriangleList", "sr_assets_t": "Assets"}
NODE = "sr_3d_world_node_handle_t"  # With its world, C#'s Node: its struct's fields and the functions that take both are Node's.

# Structs that only Native has, under their C names, besides the objects' and arguments' (_args_t).
RAW = {"sr_allocator_t", "sr_allocator_usage_t", "sr_probe_t", "sr_probe_scope_t", "sr_display_t", "sr_3d_world_animator_t", "sr_3d_world_node_t",
       "sr_3d_world_pool_t", "sr_assets_error_t", "sr_assets_entry_t"}
RAW_ENUMS = {"sr_display_rotation_t", "sr_deferred_mode_t", "sr_assets_error_kind_t"}

# A type's name is C's less sr_, 3d_ and _t, but for these.
NAMES = {"sr_3d_node_t": "PrefabNode", "sr_assets_type_t": "AssetType", **OBJECTS}

# What C's docs say of a struct that isn't so in C#.
DOCS = {"sr_backbuffer_t": "An image, and the scissor rectangle that clips drawing into it: a pixmap, which holds a colour for each pixel, or a bitmap, which holds a bit."}

# Assets are passed as Ref<T>, as they have parts that point to one another; other structs by value.
ASSETS = {"sr_3d_mesh_t", "sr_3d_sprite_t", "sr_sprite_sheet_t", "sr_font_t", "sr_3d_prefab_t", "sr_3d_scene_t", "sr_3d_skin_t"}
# Other parameters that are kept past the call, and so are Ref<T> too.
KEPT = {("sr_3d_animator_init", "clips")}

# Constants that are an enum's members: its type, whether they are flags, and the names it takes, which
# are cut by the prefix.
ENUMS = {
    "Draw": ("ushort", True, r"SR_DRAW_|SR_CLIP_(?=CHECKED_(?!NONE))"),
    "Flip": ("byte", True, r"SR_SPRITE_FLIP_"),
    "Compositing": ("byte", True, r"SR_3D_(?=(DEPTH_TEST_OFF|DEPTH_WRITE_OFF|COLOR_WRITE_OFF|BLEND_ADD)$)"),
    "TextureBlend": ("byte", False, r"SR_3D_TEXTURE_(?=(MODULATE|REPLACE)$)"),
    "TextureWrap": ("byte", True, r"SR_3D_TEXTURE_(?=REPEAT_[UV]$)"),
    "Shading": ("byte", False, r"SR_3D_SHADE_"),
    "Culling": ("byte", False, r"SR_3D_CULL_"),
    "Perspective": ("byte", False, r"SR_3D_PERSPECTIVE_(?=(CORRECT|AFFINE)$)"),
    "LightType": ("byte", False, r"SR_3D_LIGHT_"),
    "ProjectionType": ("uint", False, r"SR_3D_PROJECTION_"),
    "Anchor": ("byte", False, r"SR_3D_SPRITE_(?=(CENTER|BOTTOM)$)"),
    "ParticlesFlags": ("byte", True, r"SR_3D_PARTICLES_"),
    "Play": ("byte", True, r"SR_3D_PLAY_"),
    "AnimatorEvents": ("byte", True, r"SR_3D_ANIMATOR_"),
    "NodeKind": ("byte", False, r"SR_3D_NODE_KIND_"),
    "NodeLightType": ("byte", False, r"SR_3D_NODE_LIGHT_"),
    "NodeFlags": ("byte", True, r"SR_3D_NODE_(?=(HIDDEN|UNPICKABLE|ON_BONE|SKIN_POSED_BY_ANIMATION)$)"),
    "NodeChannelProperty": ("byte", True, r"SR_3D_NODE_CHANNEL_"),
    "SceneClear": ("byte", False, r"SR_3D_SCENE_CLEAR_"),
}
# The fields that hold them. One whose docs name an enum's constant must be here, None if it isn't one.
ENUM_FIELDS = {
    "sr_3d_material_t.compositing": "Compositing", "sr_3d_material_t.texture_blend": "TextureBlend", "sr_3d_material_t.texture_wrap": "TextureWrap",
    "sr_3d_material_t.shading": "Shading", "sr_3d_material_t.culling": "Culling", "sr_3d_material_t.perspective": "Perspective",
    "sr_3d_material_t.transparency": None, "sr_3d_material_t.diffuse_map": None, "sr_3d_material_t.diffuse": None, "sr_3d_material_t.specular": None,
    "sr_3d_material_t.emissive": None, "sr_3d_material_t.texcoord_offset": None, "sr_3d_material_t.layer": None,
    "sr_3d_projection_t.type": "ProjectionType", "sr_3d_light_t.type": "LightType", "sr_3d_animator_t.flags": "Play", "sr_3d_animator_t.events": "AnimatorEvents",
    "sr_3d_sprite_t.anchor": "Anchor", "sr_3d_sprite_t.compositing": "Compositing", "sr_3d_sprite_instance_t.flags": "Flip",
    "sr_3d_particles_emitter_t.flags": "ParticlesFlags", "sr_3d_hit_t.normal": None, "sr_draw_sprite_args_t.flags": "Flip",
    "sr_3d_draw_mesh_args_t.material": None, "sr_3d_node_t.kind": "NodeKind", "sr_3d_node_t.flags": "NodeFlags", "sr_3d_node_t.bone": None,
    "sr_3d_node_t.animation": None, "sr_3d_node_camera_t.type": "NodeProjectionType", "sr_3d_node_light_t.type": "NodeLightType",
    "sr_3d_node_channel_t.property": "NodeChannelProperty", "sr_3d_scene_t.clear": "SceneClear", "sr_3d_world_t.clear": "SceneClear",
    "sr_3d_world_node_t.kind": "NodeKind",
}
# Constants that aren't bound: the compiler's shims, the build's switches, and what Fixed and Pixel have.
UNBOUND = re.compile(r"SR_(\w+_H_|HOT|MAY_ALIAS|NOINLINE|NOIPA|UNROLL|ALWAYS_INLINE\w*|3D_HOT|DITHER\w*|ANTIALIAS|PROBE\w*|3D_DEBUG_\w+|3D_PROFILE\w*|"
                     r"ASSETS_WRITER|PIXEL_\w+|FIXED_\w+|COVERAGE_\w+|3D_PERSPECTIVE_(STEP|CORRECTION)|3D_SCANLINE_KINDS|3D_SPLIT_\w+|"
                     r"3D_DRAW_MESH_BANDS_PER_THREAD|RECORD_TEXT_GLYPHS|3D_WORLD_CHUNK_NODES|CLIP_CHECKED_NONE)$")

# Functions that C# can't call or that aren't public, though declared.
UNBOUND_FUNCTIONS = {"sr_internal_sprite_cut", "sr_spread_fold", "sr_unity_library", "sr_unity_thread", "sr_unity_draw_mesh", "sr_unity_draw_sprites",
                     "sr_unity_draw_triangle_list", "sr_unity_draw_world", "sr_unity_queued", "sr_unity_queue_failed"}
# Functions that exports.c calls another in place of, with the same parameters (sr_unity.h).
EXPORTED_AS = {"sr_3d_draw_mesh_with_args": "sr_unity_draw_mesh", "sr_3d_draw_sprites_with_args": "sr_unity_draw_sprites",
               "sr_3d_draw_triangle_list_with_args": "sr_unity_draw_triangle_list", "sr_3d_world_draw_with_args": "sr_unity_draw_world"}
# Functions that only Native has: displays, probes, scanline functions and what only they need, and
# what writes a struct that only Native has.
NATIVE_ONLY = re.compile(r"sr_(display_|probe|backbuffer_(defer|identify|band_rows)$|font_identify|3d_mesh_identify|interpolate_|set_up_|attributes_|"
                         r"draw_callback|run_serial|allocator_usage|hash_string|pixmap_mipmap$|assets_(error_text|write)|unity_)")
# Functions whose methods are written by hand, as C's have a void* or an array that a rule can't type.
HAND = {"sr_3d_world_node": "Node", "sr_3d_world_node_add": "World.AddMesh", "sr_3d_world_pick": "World.Pick", "sr_3d_z_buffer_read": "ZBuffer.Read",
        "sr_3d_linear_interpolate": "Fixed.LinearInterpolate", "sr_assets_load_with_args": "Assets.Load", "sr_assets_get": "Assets.Get",
        "sr_assets_at": "Assets.At", "sr_assets_unload": "Assets.Dispose"}
HAND_CALLS = {"sr_assets_load_with_args": "sr_unity_assets_load", "sr_assets_unload": "sr_unity_assets_unload"}

# A method's struct is the one that the function is named after, or else its first parameter's, and its
# name the rest. new is a constructor.
METHODS = {
    "sr_maths_trig": ("Fixed", "Trig"), "sr_maths_reciprocal_sqrt": ("Fixed", "ReciprocalSqrt"),
    "sr_pixmap_create_with_args": ("Backbuffer", "new"), "sr_bitmap_create": ("Backbuffer", "Bitmap"),
    "sr_pixmap_update_mipmaps": ("Backbuffer", "UpdateMipmaps"), "sr_3d_animation_pose": ("AnimationClip", "Pose"), "sr_3d_animator_init": ("Animator", "new"),
    "sr_3d_perspective_init": ("Projection", "Perspective"), "sr_3d_orthographic_init": ("Projection", "Orthographic"),
    "sr_3d_draw_triangle_list_with_args": ("TriangleList", "Draw"), "sr_3d_prefab_node_find": ("Prefab", "FindNode"),
    "sr_3d_world_instance_node": ("Node", "NodeAt"), "sr_3d_hit_texcoords": ("Hit", "Texcoords"),
}
# Parameters: those that C# doesn't have, as they are always NULL, and those with a default, moved last.
DROPPED = {("sr_pixmap_create_with_args", "pixmap_data"), ("sr_bitmap_create", "bitmap_data")}
DEFAULTS = {("sr_draw_text", "w"), ("sr_draw_text", "h"), ("sr_3d_world_node_play", "blend_seconds"), ("sr_3d_animator_play", "blend_seconds"), ("sr_3d_animator_init", "clip")}
PARAMETER_NAMES = {("sr_draw_sprite_with_args", "args.flags"): "flip"}
# The flags that a function takes, by the parameter's name, and what it returns.
FLAG_PARAMETERS = {"sr_3d_animator_play": "Play", "sr_3d_world_node_play": "Play"}
RETURNED_ENUMS = {"sr_3d_animator_advance": "AnimatorEvents", "sr_scissor_check_rect": "Draw"}
# Points, vectors and arrays, whose lengths a pointer doesn't tell.
VECTORS = {"point": 3, "direction": 3, "eye": 3, "target": 3, "up": 3, "center": 3, "uv": 2}
LENGTHS = {("sr_3d_draw_mesh_with_args", "materials"): "mesh.value.submeshesCount"}     # What an optional array needs at least.
SPANS = {("coords", "count"): ("Point", 2), ("sprites", "count"): ("SpriteInstance", 1), ("instances", "count"): ("MeshInstance", 1)}

# An object's fields that are properties: "get", "ref" (to change in place) or None. Those not here go by
# their docs: "Internal:" is None, "To read:" or "Read-only" is "get", and the rest are "ref".
PROPERTIES = {
    "sr_backbuffer_t": {"buffer": None, "width": "get", "height": "get", "pitch": "get", "scissor_x0": "get", "scissor_y0": "get", "scissor_x1": "get",
                        "scissor_y1": "get", "display": None, "mipmaps_count": "get"},
    "sr_3d_z_buffer_t": {"depth": None, "cleared": None, "width": "get", "height": "get", "segment_shift": None, "allocator": None, "target": None, "source": None,
                         "version": None, "far_rows": None, "source_covered": None, "serial": None, "recording": None, "recording_presents": None},
    "sr_3d_particles_t": {"sprites": None, "count": "get"},
    "sr_3d_world_t": {},
    "sr_3d_world_node_t": {"object": None},
}

# Node.world is the world that it is in.
PROPERTY_NAMES = {"sr_3d_world_node_t.world": "drawnTransform"}

SCALARS = {"int8_t": "sbyte", "uint8_t": "byte", "int16_t": "short", "uint16_t": "ushort", "int32_t": "int", "uint32_t": "uint", "uint64_t": "ulong", "size_t": "nuint",
           "int": "int", "bool": "bool", "sr_fixed_t": "Fixed", "sr_pixel_t": "Pixel", "sr_pixel_argb_t": "uint", "sr_alpha_texel_t": "uint", "sr_3d_depth_t": "ushort",
           NODE: "uint"}
WIDENED = {"sbyte": "int", "byte": "int", "short": "int", "ushort": "int"}  # What a call takes and returns by value.
PIXEL_BITS = {"uint32_t": "System.UInt32", "uint16_t": "System.UInt16"}     # What sr_pixel_t is, as C#'s PixelBits.
KEYWORDS = {"object", "event", "ref", "out", "in", "params", "base", "fixed", "lock"}


class BindingError(Exception):
    pass


# ---------------------------------------------------------------------------------------
# Reading the headers

class Type:
    """A C type: base is its name less const and struct, stars how many pointers, dims an array's sizes."""
    def __init__(self, text):
        self.text = text
        self.function = "(*)" in text
        self.dims = [int(n) for n in re.findall(r"\[(\d+)\]", text)]
        plain = re.sub(r"\[\d+\]", "", text)
        self.stars = 0 if self.function else plain.count("*")
        self.base = "" if self.function else re.sub(r"\b(const|struct|enum)\b|\*", "", plain).strip()
        self.const = plain.startswith("const ")     # What it points to can't be changed.


def syntax_tree(text, pixel_format):
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, "bindings.c")
        with open(path, "w") as f:
            f.write(text)
        includes = ["-I" + os.path.join(REPO, os.path.dirname(h)) for h in HEADERS[:-1]] + ["-I" + os.path.join(REPO, os.path.dirname(HEADERS[-1]))]
        # The folder of sr_unity.h has an assert.h of its own, which is harmless here.
        command = ["clang", "-Xclang", "-ast-dump=json", "-fsyntax-only", "-w", "-D" + pixel_format] + FLAGS + includes + [path]
        ran = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        if ran.returncode != 0:
            raise BindingError("clang: " + ran.stderr.decode())
        return json.loads(ran.stdout)


def comment_text(block):
    """A comment's text without its stars and slashes."""
    lines = [re.sub(r"^\s*(/\*\*+|\*/|\*(?=\s|$)|///<?)", "", re.sub(r"\*/\s*$", "", line)) for line in block.split("\n")]
    return "\n".join(line[2:] if line.startswith("  ") else line.strip() for line in lines).strip("\n")


class Headers:
    """The public declarations of the headers in a pixel format, in order: structs, enums, functions and constants."""
    def __init__(self, pixel_format):
        self.pixel_format = pixel_format
        self.structs, self.enums, self.functions, self.constants, self.typedefs, self.positional = {}, {}, {}, {}, {}, {}
        self.text = ""
        for path in HEADERS:
            with open(os.path.join(REPO, path)) as f:
                text = f.read()
            self.text += "\n" + re.split(r"\n#if defined\(SR_\w*IMPLEMENTATION\)", text)[0]
        include = "".join('#include "%s"\n' % os.path.basename(h) for h in HEADERS)
        self.read_tree(syntax_tree(include, pixel_format))
        self.read_constants(include)
        for m in re.finditer(r"#define (sr_\w+)\([^)]*\.\.\.\) \\\n\s*(sr_\w+)\(.*?\{ \.(\w+) = __VA_ARGS__", self.text):
            self.positional[m.group(2)] = m.group(3)

    def read_tree(self, tree):
        file, records = None, {}
        ours = tuple(os.path.basename(h) for h in HEADERS)
        for node in tree["inner"]:
            loc = node.get("loc", {})
            for part in (loc, loc.get("spellingLoc", {}), loc.get("expansionLoc", {})):
                file = part.get("file", file)
            if file is None or os.path.basename(file) not in ours:
                continue
            kind, name = node["kind"], node.get("name", "")
            if kind in ("RecordDecl", "EnumDecl"):
                records[node["id"]] = node
                if name and node.get("completeDefinition"):
                    self.add_record(name, node)
            elif kind == "TypedefDecl":
                inner = node.get("inner", [{}])[0]
                owned = inner.get("ownedTagDecl") or inner.get("decl") or {}
                record = records.get(owned.get("id"))
                if record is not None and (record["kind"] == "EnumDecl" or record.get("completeDefinition")):
                    self.add_record(name, record)
                elif record is None:
                    self.typedefs[name] = node["type"]["qualType"]
            elif kind == "FunctionDecl" and name.startswith("sr_") and name not in self.functions:
                self.add_function(name, node)

    def add_record(self, name, node):
        if node["kind"] == "EnumDecl":
            self.enums[name] = [(m["name"], self.doc_of_member(m["name"])) for m in node["inner"] if m["kind"] == "EnumConstantDecl"]
        elif node["tagUsed"] == "struct":
            text = self.text_of_struct(name)
            fields = []
            for f in node.get("inner", []):
                if f["kind"] == "FieldDecl":
                    m = re.search(r"\b" + f["name"] + r"\)?(\([^;\n]*\))?(\[\w+\])*;\s*///<([^\n]*)", text)
                    fields.append((f["name"], Type(f["type"]["qualType"]), m.group(3).strip() if m else ""))
            if name not in ("sr_unity_library_t", "sr_unity_thread_t"):     # The bindings' own.
                self.structs[name] = fields

    def add_function(self, name, node):
        parameters = [(p.get("name", "p%d" % i), Type(p["type"]["qualType"])) for i, p in enumerate(p for p in node.get("inner", []) if p["kind"] == "ParmVarDecl")]
        returns = Type(re.match(r"(.*?)\s*\(", node["type"]["qualType"]).group(1))
        at = re.search(r"\n(?![#/ ])[^\n;=]*\b" + name + r"\([^\n]*", self.text)
        doc = self.comment_before(at.start()) if at else ""
        self.functions[name] = {"name": name, "parameters": parameters, "returns": returns, "doc": doc, "inline": bool(node.get("inline"))}

    def comment_before(self, at):
        """The comment that ends just before a declaration, or nothing."""
        before = self.text[:at].rstrip()
        if before.endswith("*/"):
            return comment_text(before[before.rfind("/**"):])
        lines = []
        for line in reversed(before.split("\n")):
            if not line.startswith("///"):
                break
            lines.insert(0, line)
        return comment_text("\n".join(lines))

    def text_of_struct(self, name):
        end = re.search(r"\n\} " + name + ";", self.text)
        if end:
            return self.text[self.text.rfind("\ntypedef struct", 0, end.start()):end.end()]
        start = re.search(r"\nstruct " + name + r"\n\{", self.text)
        return self.text[start.start():self.text.find("\n};", start.start())] if start else ""

    def doc_of_type(self, name):
        if name in DOCS:
            return DOCS[name]
        opaque = self.text.find("\ntypedef struct %s %s;" % (name, name))
        if opaque >= 0 and self.comment_before(opaque):
            return self.comment_before(opaque)
        if name in self.enums:
            return self.comment_before(self.text.rfind("\ntypedef enum", 0, re.search(r"\n\} " + name + ";", self.text).start()))
        text = self.text_of_struct(name)
        return self.comment_before(self.text.find(text)) if text else ""

    def doc_of_member(self, name):
        m = re.search(r"\n\s+" + name + r"\b[^\n]*?///<([^\n]*)", self.text)
        return m.group(1).strip() if m else ""

    def read_constants(self, include):
        """The values of the public constants, as clang works them out in an enum of our own."""
        names = []
        for m in re.finditer(r"\n\s*#define (SR_\w+)(?!\w|\()[ \t]+\S", self.text):
            if m.group(1) not in names and not UNBOUND.match(m.group(1)):
                names.append(m.group(1))
        probes = "".join("enum { probe_%s = (int64_t)(%s) };\n" % (n, n) for n in names)
        values = {}
        for node in syntax_tree(include + probes, self.pixel_format)["inner"]:
            for m in node.get("inner", []) if node["kind"] == "EnumDecl" else []:
                if m.get("name", "").startswith("probe_"):
                    inner = m["inner"][0]
                    while "value" not in inner:
                        inner = inner["inner"][0]
                    values[m["name"][6:]] = int(inner["value"])
        for name in names:
            at = re.search(r"\n\s*#(ifndef|define) " + name + r"\b", self.text)
            self.constants[name] = (values[name], self.comment_before(at.start()))


# ---------------------------------------------------------------------------------------
# Names and docs

def pascal(name):
    return "".join(word[:1].upper() + word[1:] for word in name.split("_") if word)


def camel(name):
    name = pascal(name)
    name = name[:1].lower() + name[1:]
    return "@" + name if name in KEYWORDS else name


def stem(name):
    return re.sub(r"^sr_(3d_)?", "", re.sub(r"_t$", "", re.sub(r"_with_args$", "", name)))


def member(name, prefix):
    """An enum's member: 90 for ROTATION_90 would be no name."""
    name = pascal(re.sub("^(" + prefix + ")", "", name).lower())
    return name if not name[:1].isdigit() else "_" + name


class Docs:
    """Turns the headers' comments into C#'s, with C#'s names."""
    def __init__(self):
        self.names = {"NULL": "null", "SR_FIXED_1": "1", "SR_FIXED_MAX": "Fixed.MaxValue", "sr_fixed_t": "Fixed", "sr_pixel_t": "Pixel", NODE: "Node",
                      "sr_pixel": "Pixel", "SR_CLIP_CHECKED_NONE": "0", "SR_3D_WORLD_NODE_NONE": "default", "SR_FIXED_EPSILON": "Fixed.Epsilon", "sr_alpha_texel": "Native.sr_alpha_texel"}

    def text(self, text, parameters=None):
        text = re.sub(r"@code.*?@endcode", "", text, flags=re.S)
        text = re.sub(r"@(ingroup|name|todo)[^\n]*", "", text)
        text = re.sub(r"@see\b", "See", text)
        text = re.sub(r"@(p|c|e|ref|note|brief)\b\s*", "", text)
        text = text.replace("**", "").replace("`", "")

        def name(m):
            whole, base, field = m.group(0), m.group(1), m.group(3)
            if parameters and base in parameters and not field:
                return parameters[base]
            if base not in self.names:
                return whole
            value = self.names[base]
            return value + ((" " if value.endswith("'s") else ".") + camel(field) if field else "") + (m.group(2) or "")
        text = re.sub(r"\b([A-Za-z_]\w*)(\(\))?(?:::(\w+))?", name, text)
        text = re.sub(r"\b(\w+)->(\w+)", lambda m: m.group(1) + "." + camel(m.group(2)), text)
        text = re.sub(r"\bnew (\w+)\(\)", r"new \1(...)", text)
        text = re.sub(r"\b([Aa])n (?=[B-DF-HJ-NP-TV-Z][a-z])", r"\1 ", text)     # Was an sr_.
        return text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")

    def paragraphs(self, text, parameters=None):
        found = [re.sub(r"\s+", " ", p).strip() for p in re.split(r"\n\s*\n|\n(?=\s*- )", self.text(text, parameters))]
        return [p for p in found if p]

    def comment(self, doc, indent, parameters=None, returns=True):
        """A declaration's comment as lines of C#. parameters gives C#'s names of those it has."""
        parts = re.split(r"(?:^|\n)\s*@(param(?:\[[a-z,]+\])?\s+\w+|return)\b", doc)
        paragraphs = self.paragraphs(parts[0], parameters)
        lines = []
        if paragraphs:
            lines += self.wrap("summary", "", paragraphs[0])
            if len(paragraphs) > 1:
                lines += self.wrap("remarks", "", "".join("<para>%s</para>" % p for p in paragraphs[1:]))
        for tag, text in zip(parts[1::2], parts[2::2]):
            text = " ".join(self.paragraphs(text, parameters))
            if tag == "return":
                if returns:
                    lines += self.wrap("returns", "", text)
            else:
                name = tag.split()[-1]
                if parameters and name in parameters:
                    lines += self.wrap("param", ' name="%s"' % parameters[name].lstrip("@"), text)
        return "".join("%s/// %s\n" % (indent, line) for line in lines)

    @staticmethod
    def wrap(tag, attributes, text):
        if re.match(r"[a-z]+[ ,'.-]", text) and not re.match(r"[a-z]+ (==|=|is )", text):
            text = text[0].upper() + text[1:]
        words, lines, line = ("<%s%s>%s</%s>" % (tag, attributes, text, tag)).split(" "), [], ""
        for word in words:
            if line and len(line) + 1 + len(word) > 110:
                lines.append(line)
                line = word
            else:
                line = line + " " + word if line else word
        return lines + [line]


# ---------------------------------------------------------------------------------------
# Writing the bindings

HEAD = "// Made by unity_exporter/native/make_bindings.py from the library's headers: don't edit it.\n"


class Bindings:
    def __init__(self, headers):
        self.h = headers
        self.docs = Docs()
        self.arrays = {}            # Structs of an array's elements, by name: (element's C# type, count).
        self.enum_values = {}       # Each enum of constants: (name, value, doc) of its members.
        self.native_constants = []
        self.exported = [f for f in headers.functions.values() if f["name"] not in UNBOUND_FUNCTIONS]
        self.index = {f["name"]: i for i, f in enumerate(self.exported)}
        self.raw = [n for n in headers.structs if n in RAW or n in OBJECTS or n.endswith("_args_t")]
        self.public = [n for n in headers.structs if n not in self.raw]
        self.opaque = sorted({t.base for f in self.exported for _, t in f["parameters"] + [("", f["returns"])]} |
                             {t.base for s in headers.structs.values() for _, t, _ in s})
        self.opaque = [n for n in self.opaque if n.startswith("sr_") and n not in headers.structs and n not in headers.enums and n not in SCALARS and
                       n not in headers.typedefs and n != "sr_handle_t"]
        self.sort_constants()
        self.name_everything()

    def error(self, what):
        raise BindingError(what)

    # Names ------------------------------------------------------------------------------

    def cs_name(self, name):
        if name in self.h.enums and name not in RAW_ENUMS or name in self.public or name in OBJECTS:
            return NAMES.get(name) or pascal(stem(name))
        return name

    def sort_constants(self):
        for name, (value, doc) in self.h.constants.items():
            groups = [g for g, (_, _, prefix) in ENUMS.items() if re.match(prefix, name)]
            if len(groups) > 1:
                self.error("%s is in the enums %s" % (name, ", ".join(groups)))
            if groups:
                self.enum_values.setdefault(groups[0], []).append((name, value, doc))
            else:
                self.native_constants.append((name, value, doc))
        for group in ENUMS:
            if group not in self.enum_values:
                self.error("no constant is in the enum %s" % group)

    def name_everything(self):
        names = self.docs.names
        for name in list(self.h.structs) + list(self.h.enums) + self.opaque:
            names[name] = self.cs_name(name) if self.cs_name(name) != name else "Native." + name
        names["sr_3d_world_node_t"] = "Node"
        for group, members in self.enum_values.items():
            for name, _, _ in members:
                names.setdefault(name, group + "." + member(name, ENUMS[group][2]))
        for name, _, _ in self.native_constants:
            names.setdefault(name, "Native." + name)
        for name, members in self.h.enums.items():
            for m, _ in members:
                names[m] = names[name] + "." + self.enum_member(name, m)
        for f in self.exported:
            name = f["name"]
            if f["inline"] or NATIVE_ONLY.match(name):
                method = "Native." + name
            elif name in HAND:
                method = HAND[name]
            else:
                owner, short = self.owner_of(f)
                method = "%s.%s" % (owner, "Dispose" if short in ("destroy", "unload") else short) if short != "new" else "new " + owner
            names[name] = names[re.sub("_with_args$", "", name)] = method
            for _, t in f["parameters"]:
                if t.base.endswith("_args_t") and not method.startswith("Native."):
                    names[t.base] = method + "()'s"

    def enum_member(self, enum, name):
        common = os.path.commonprefix([m for m, _ in self.h.enums[enum]])
        common = common[:common.rfind("_") + 1]
        return member(name, re.escape(common))

    # Types ------------------------------------------------------------------------------

    def native_type(self, t, blittable=False):
        """The C# type of a value or pointer in Native: blittable, as the function pointers take it."""
        if t.function or t.base in self.h.typedefs and t.base not in SCALARS and t.stars == 0:
            return "IntPtr"
        if t.base == "sr_handle_t":
            return "void*" + "*" * t.stars
        if t.base in ("void", "char"):
            return {"void": "void", "char": "byte"}[t.base] + "*" * t.stars
        if t.base in SCALARS:
            scalar = SCALARS[t.base]
            if blittable and t.stars == 0:
                scalar = {"bool": "byte", "Fixed": "int", "Pixel": "PixelBits"}.get(scalar, scalar)
            return scalar + "*" * t.stars
        if t.base in self.h.enums:
            return ("uint" if blittable and t.stars == 0 else self.cs_name(t.base)) + "*" * t.stars
        if t.base in OBJECTS or t.base in self.h.structs or t.base in self.opaque or t.base == "sr_3d_particle_motion_t":
            return (t.base if t.base in OBJECTS or t.base in self.raw or t.base in self.opaque else self.cs_name(t.base)) + "*" * t.stars
        self.error("no rule for the type " + t.text)

    def field_type(self, struct, field, t, doc):
        """The C# type of a struct's field."""
        key = "%s.%s" % (struct, field)
        named = [g for g, members in self.enum_values.items() if any(re.search(r"\b" + n + r"\b", doc) for n, _, _ in members)]
        if key in ENUM_FIELDS:
            if ENUM_FIELDS[key] is not None:
                return ENUM_FIELDS[key]
        elif named and t.stars == 0 and t.base in ("uint8_t", "uint16_t", "uint32_t") and not t.dims and not doc.startswith("Internal"):
            self.error("%s's docs name %s's constants: add it to ENUM_FIELDS" % (key, named[0]))
        if t.dims:
            return self.array_type(struct, field, t)
        if struct.endswith("_args_t") or t.function:
            return self.native_type(t)
        if t.stars and t.base in OBJECTS:
            return OBJECTS[t.base] if t.stars == 1 else self.native_type(t)
        if t.stars and (t.base in self.public or t.base in SCALARS):
            element = self.cs_name(t.base) if t.base in self.public else SCALARS[t.base]
            return "Ref<" * t.stars + element + ">" * t.stars
        if t.stars and t.base == "void" and struct in self.public:
            return "IntPtr"
        return self.native_type(t)

    def array_type(self, struct, field, t):
        element = SCALARS.get(t.base) or self.cs_name(t.base)
        if t.stars:
            return None
        if element == "Fixed" and t.dims in ([2], [3]):
            return "Vector%d" % t.dims[0]
        if element == "Fixed" and t.dims == [3, 3]:
            return "Matrix3"
        if element == "byte" and "color" in field:
            return {3: "ColorRGB", 4: "ColorRGBA"}[t.dims[0]]
        if len(t.dims) != 1:
            self.error("no rule for the array %s.%s" % (struct, field))
        name = "%s%d" % ({"ushort": "UShort"}.get(element) or pascal(element), t.dims[0])
        self.arrays[name] = (element, t.dims[0])
        return name

    # Structs and enums ------------------------------------------------------------------

    def fields_of(self, struct):
        """(C# name, C# type, C name, C type, doc) of each field. An array of pointers is a field each."""
        found = []
        for name, t, doc in self.h.structs[struct]:
            cs = camel(name) if struct in self.public else ("@" + name if name in KEYWORDS else name)
            kind = self.field_type(struct, name, t, doc)
            if kind is None:
                for i in range(t.dims[0]):
                    found.append(("%s_%d" % (cs, i), self.native_type(t), "%s[%d]" % (name, i), t, doc))
            else:
                found.append((cs, kind, name, t, doc))
        return found

    def struct(self, name, indent, public):
        cs = self.cs_name(name) if public else name
        lines = [self.docs.comment(self.h.doc_of_type(name), indent)]
        lines.append("%s[StructLayout(LayoutKind.Sequential)]\n%spublic unsafe partial struct %s\n%s{\n" % (indent, indent, cs, indent))
        for field, kind, c_name, _, doc in self.fields_of(name):
            lines.append(self.docs.comment(doc, indent + "\t"))
            access = "internal" if c_name == "reserved" else "public"
            lines.append("%s\t%s %s %s;\n" % (indent, access, kind, field))
        lines.append("%s}\n\n" % indent)
        return "".join(lines)

    def enum(self, name, underlying, flags, members, doc, indent):
        """members are (C# name, value, doc)."""
        lines = [doc]
        lines.append("%s%spublic enum %s : %s\n%s{\n" % (indent, "[Flags]\n" + indent if flags else "", name, underlying, indent))
        if flags and all(value != 0 for _, value, _ in members):
            lines.append("%s\tNone = 0,\n" % indent)
        for cs, value, text in members:
            lines.append(self.docs.comment(text, indent + "\t"))
            lines.append("%s\t%s = %s,\n" % (indent, cs, hex(value) if flags and value > 9 else value))
        lines.append("%s}\n\n" % indent)
        return "".join(lines)

    def types_file(self):
        out = [HEAD, "using System;\nusing System.Runtime.InteropServices;\n\nnamespace SR\n{\n"]
        for group, (underlying, flags, prefix) in ENUMS.items():
            members = [(member(n, prefix), v, re.sub(r"^\S+::\w+( and \S+)?: ", "", d)) for n, v, d in self.enum_values[group]]
            what = "Flags" if flags else "Values"
            out.append(self.enum(group, underlying, flags, members, "\t/// <summary>%s that C names %s.</summary>\n" % (what, self.c_names(group)), "\t"))
        # A node's camera has a projection's type in a byte.
        out.append(self.enum("NodeProjectionType", "byte", False, [(member(n, ENUMS["ProjectionType"][2]), v, d) for n, v, d in self.enum_values["ProjectionType"]],
                             "\t/// <summary>ProjectionType, as a prefab's camera holds it.</summary>\n", "\t"))
        for name, members in self.h.enums.items():
            if name in RAW_ENUMS:
                continue
            values = self.values_of(name)
            flags = name == "sr_backbuffer_type_t"
            out.append(self.enum(self.cs_name(name), "uint", flags, [(self.enum_member(name, m), values[m], d) for m, d in members],
                                 self.docs.comment(self.h.doc_of_type(name), "\t"), "\t"))
        for name in self.public:
            out.append(self.struct(name, "\t", True))
        for name, (element, count) in sorted(self.arrays.items()):
            if name in self.used_arrays(self.public):
                out.append(self.array(name, element, count))
        return self.finish(out)

    def used_arrays(self, structs):
        return {kind for s in structs for _, kind, _, _, _ in self.fields_of(s)}

    def c_names(self, group):
        names = [n for n, _, _ in self.enum_values[group]]
        return " and ".join(names) if len(names) < 3 else "%s to %s" % (names[0], names[-1])

    def array(self, name, element, count):
        lines = ["\t/// <summary>%d in a row, as a C array holds them.</summary>\n" % count]
        lines.append("\t[StructLayout(LayoutKind.Sequential)]\n\tpublic unsafe struct %s\n\t{\n" % name)
        lines.append("\t\tprivate %s %s;\n" % (element, ", ".join("_%d" % i for i in range(count))))
        lines.append("\t\tpublic const int Length = %d;\n" % count)
        lines.append("\t\tpublic %s this[int index]\n\t\t{\n" % element)
        lines.append("\t\t\treadonly get { fixed (%s* first = &_0) { return first[Library.Index(index, Length)]; } }\n" % element)
        lines.append("\t\t\tset { fixed (%s* first = &_0) { first[Library.Index(index, Length)] = value; } }\n\t\t}\n\t}\n\n" % element)
        return "".join(lines)

    def values_of(self, enum):
        """A C enum's values: those of its members' text, or counted."""
        end = re.search(r"\n\} " + enum + ";", self.h.text)
        body = self.h.text[self.h.text.rfind("\ntypedef enum", 0, end.start()):end.start()]
        values, last = {}, -1
        for m in re.finditer(r"\n\s+(\w+)(?: = ([^,/\n]+))?,?\s*///<", body):
            last = eval(m.group(2)) if m.group(2) else last + 1     # A number or a shift.
            values[m.group(1)] = last
        missing = [m for m, _ in self.h.enums[enum] if m not in values]
        if missing:
            self.error("no value found for " + ", ".join(missing))
        return values

    # Native -----------------------------------------------------------------------------

    def native_parameters(self, f):
        """The parameters that C# gives a function: those by value that are structs are pointers, and
        allocators are left out."""
        found = []
        for name, t in f["parameters"]:
            if t.base == "sr_allocator_t" and t.stars == 0:
                continue
            by_value = t.stars == 0 and t.base in self.h.structs
            found.append((name, Type("const " + t.text + " *") if by_value else t, by_value))
        return found

    def native_function(self, f):
        name, returns = f["name"], f["returns"]
        parameters = self.native_parameters(f)
        result = None if returns.base == "void" and returns.stars == 0 else self.native_type(returns)
        blittable = None if result is None else self.native_type(returns, True)
        types = ([blittable + "*"] if result else []) + [self.native_type(t, True) for _, t, _ in parameters] + ["byte"]
        arguments = ["&result"] if result else []
        for p, t, _ in parameters:
            kind, blit, cs = self.native_type(t), self.native_type(t, True), "@" + p if p in KEYWORDS else p
            arguments.append(cs if kind == blit else "%s.bits" % cs if kind in ("Fixed", "Pixel") else "(byte)(%s ? 1 : 0)" % cs if kind == "bool" else "(%s)%s" % (blit, cs))
        doc = self.docs.comment(f["doc"], "\t\t", {p: ("@" + p if p in KEYWORDS else p) for p, _, _ in parameters}, result is not None) \
            if f["inline"] or NATIVE_ONLY.match(name) else "\t\t/// <summary>See %s().</summary>\n" % self.docs.names[name]
        signature = ", ".join("%s %s" % (self.native_type(t), "@" + p if p in KEYWORDS else p) for p, t, _ in parameters)
        access = "internal" if name.startswith("sr_unity_") and name != "sr_unity_free" else "public"
        lines = [doc, "\t\t%s static %s %s(%s)\n\t\t{\n" % (access, result or "void", name, signature)]
        if result:
            lines.append("\t\t\t%s result;\n" % blittable)
        lines.append("\t\t\tif (((delegate* unmanaged[Cdecl]<%s>)Library.Function(%d))(%s) != 0) { throw Library.Failed(\"%s\"); }\n" % (
            ", ".join(types), self.index[name], ", ".join(arguments), name))
        if result:
            lines.append("\t\t\treturn %s;\n" % ("result" if result == blittable else "new %s(result)" % result if result in ("Fixed", "Pixel") else
                                                "result != 0" if result == "bool" else "(%s)result" % result))
        lines.append("\t\t}\n\n")
        return "".join(lines)

    def native_file(self):
        out = [HEAD, "using System;\nusing System.Runtime.InteropServices;\nusing PixelBits = %s;\n\nnamespace SR\n{\n" % PIXEL_BITS[self.h.typedefs["sr_pixel_t"]]]
        out.append("\t/// <summary>\n\t/// The library's functions under their C names, with C's pointers, for what the methods don't offer. Each throws an\n"
                   "\t/// <see cref=\"AssertException\"/> if an assert fails in it. Every allocator is the bindings' own, so none is a parameter,\n"
                   "\t/// and an args struct's is ignored. What takes a function takes its address, which must stay valid while it is used.\n\t/// </summary>\n")
        out.append("\tpublic static unsafe partial class Native\n\t{\n")
        out.append("\t\tinternal const uint Hash = 0x%08x;\n\t\tinternal const int FunctionsCount = %d;\n\n" % (self.hash(), len(self.exported)))
        for name, value, doc in self.native_constants:
            out.append(self.docs.comment(doc, "\t\t"))
            out.append("\t\tpublic const %s %s = %s;\n" % ("uint" if value > 0x7fffffff else "int", name, value))
        out.append("\n")
        for name in self.opaque:
            out.append("\t\t/// <summary>Known only by its address.</summary>\n\t\tpublic struct %s { }\n\n" % name)
        for name in sorted(RAW_ENUMS):
            values = self.values_of(name)
            out.append(self.enum(name, "uint", False, [(self.enum_member(name, m), values[m], d) for m, d in self.h.enums[name]],
                                 self.docs.comment(self.h.doc_of_type(name), "\t\t"), "\t\t"))
        for name in self.raw:
            out.append(self.struct(name, "\t\t", False))
        for name in sorted(self.used_arrays(self.raw) & set(self.arrays)):
            if name not in self.used_arrays(self.public):
                out.append(re.sub(r"(?m)^\t", "\t\t", self.array(name, *self.arrays[name])))
        for f in self.exported:
            out.append(self.native_function(f))
        out.append("\t}\n")
        return self.finish(out)

    def signature(self, f):
        return "%s %s(%s)" % (f["returns"].text, f["name"], ", ".join("%s %s" % (t.text, p) for p, t in f["parameters"]))

    def hash(self):
        """FNV-1a of all that C# and C must agree on."""
        text = "\n".join(["sr_pixel_t " + self.h.typedefs["sr_pixel_t"]] + [self.signature(f) for f in self.exported] +
                         ["%s { %s }" % (s, "; ".join("%s %s" % (t.text, n) for n, t, _ in fields)) for s, fields in self.h.structs.items()] +
                         ["%s %d" % (n, v) for n, (v, _) in self.h.constants.items()])
        value = 2166136261
        for byte in text.encode():
            value = (value ^ byte) * 16777619 & 0xffffffff
        return value

    # Methods ----------------------------------------------------------------------------

    def owner_of(self, f):
        """A method's struct in C#, and its name."""
        name = f["name"]
        if name in METHODS:
            return METHODS[name]
        short, types = stem(name), [t.base for _, t in f["parameters"]]
        if short.startswith("world_node_") and NODE in types:
            return "Node", pascal(short[len("world_node_"):])
        candidates = [n for n in list(OBJECTS) + self.public if n in types or n == f["returns"].base]
        for n in sorted(candidates, key=lambda n: -len(stem(n))):
            if short.startswith(stem(n) + "_"):
                rest = short[len(stem(n)) + 1:]
                return self.cs_name(n), "new" if rest == "create" else rest if rest in ("destroy", "unload") else pascal(rest)
        if types and types[0] in list(OBJECTS) + self.public:
            return self.cs_name(types[0]), pascal(short)
        if short.startswith("assets_"):
            return "Assets", pascal(short[len("assets_"):])
        self.error("no rule for whose method %s is: add it to METHODS, HAND or NATIVE_ONLY" % name)

    def parameter_docs(self, f):
        found = {}
        for m in re.finditer(r"@param(\[[a-z,]+\])?\s+(\w+)(.*?)(?=\n\s*@(?:param|return|see|code)|\Z)", f["doc"], re.S):
            found[m.group(2)] = (m.group(1) or "", m.group(3))
        return found

    def method(self, f):
        """A method as (struct, text)."""
        name, owner_name = f["name"], self.owner_of(f)
        owner, short = owner_name
        docs = self.parameter_docs(f)
        call, before, fixed, before_args, required, optional, shown = [], [], [], [], [], [], {}
        receiver_seen = static = False
        result = after = None                   # The C# type returned and the expression, if a parameter gives it.
        readonly = True
        parameters = [(n, t, None) for n, t in f["parameters"]]

        def pin(kind, variable, of):
            pinned = variable.lstrip("@") + "Pointer"
            fixed.append("fixed (%s* %s = %s)" % (kind, pinned, of))
            return pinned

        def by_value(kind, variable, t):
            """A value parameter's type in C#, and what is passed."""
            scalar = SCALARS.get(t.base)
            if t.base == "sr_pixel_argb_t":
                return "UnityEngine.Color32", "Library.Argb(%s)" % variable
            if t.base in self.h.enums:
                return self.cs_name(t.base), variable
            if scalar in WIDENED:
                return "int", 'Library.%s(%s, nameof(%s))' % (pascal(scalar), variable, variable)
            if scalar:
                return scalar, variable
            self.error("%s: no rule for the parameter %s %s" % (name, t.text, variable))

        def argument(n, t, doc, direction, c_field=None, struct=None, is_optional=False):
            """Adds a parameter: what is passed for it is returned."""
            nonlocal result, after, static
            key = (name, n if c_field is None else "args." + n)
            variable = camel(PARAMETER_NAMES.get(key, n))
            shown[n] = variable
            nullable = "NULL" in doc or is_optional
            to = optional if is_optional or (name, n) in DEFAULTS else required

            def add(kind, default="default"):
                default = {"int": "0", "uint": "0", "bool": "false"}.get(kind, default)
                to.append("%s %s%s" % (kind, variable, " = " + default if to is optional else ""))
            enum = ENUM_FIELDS.get("%s.%s" % (struct, n)) if struct else None
            if enum:
                add(enum)
                return variable
            if t.stars == 0:
                if t.base == NODE and owner == "World":
                    optional.append("Node %s = default" % variable)
                    return "ParentHandle(%s)" % variable
                if t.base == NODE:
                    add("Node")
                    return "%s.HandleIn(world)" % variable
                kind, value = by_value(None, variable, t)
                add(kind)
                return value
            if t.stars == 1 and t.base == "char":
                add("ReadOnlySpan<char>")
                before.append("Span<byte> %sBytes = Library.Utf8Size(%s) <= Library.StackSize ? stackalloc byte[Library.StackSize] : new byte[Library.Utf8Size(%s)];" % (variable, variable, variable))
                before.append("Library.Utf8(%s, %sBytes);" % (variable, variable))
                return pin("byte", variable, "%sBytes" % variable)
            if t.stars == 1 and t.base in OBJECTS:
                add(OBJECTS[t.base])
                return "%s.%s" % (variable, "liveOrNull" if nullable else "live")
            if t.stars == 2 and t.base in self.public:
                add("ReadOnlySpan<Ref<%s>>" % self.cs_name(t.base))
                before.append("Library.AtLeast(%s.Length, %s, nameof(%s));" % (variable, LENGTHS[name, n], variable))
                return "(%s**)%s" % (self.cs_name(t.base), pin("Ref<%s>" % self.cs_name(t.base), variable, variable))
            vector = VECTORS.get("point" if n == "result" else n) if t.base == "sr_fixed_t" else None
            if t.stars != 1 or vector is None and t.base not in self.public and "out" not in direction:
                self.error("%s: no rule for the parameter %s %s" % (name, t.text, n))
            kind = "Vector%d" % vector if vector else self.cs_name(t.base) if t.base in self.public else SCALARS[t.base]
            pointed = "(Fixed*)" if vector else ""
            if direction == "[out]":
                outs = sum(1 for d, _ in docs.values() if d == "[out]")
                if f["returns"].base == "void" and outs == 1:
                    before.append("%s %sValue;" % (kind, variable))
                    result, after = kind, "%sValue" % variable
                    shown.pop(n)
                    return "%s&%sValue" % (pointed, variable)
                wide = WIDENED.get(kind, kind)
                to.append("out %s %s" % (wide, variable))
                before.append("%s %sValue;" % (kind, variable))
                outputs.append("%s = %sValue;" % (variable, variable))
                return "&%sValue" % variable
            if direction == "[in,out]":
                to.append("ref %s %s" % (kind, variable))
                return pin(kind, variable, "&%s" % variable)
            if t.base in ASSETS or (name, n) in KEPT:
                add("Ref<%s>" % kind)
                return "%s.%s" % (variable, "pointer" if nullable else "Live(nameof(%s))" % variable)
            if nullable:
                add("%s?" % kind, "null")
                before.append("%s %sValue = %s.GetValueOrDefault();" % (kind, variable, variable))
                return "%s.HasValue ? %s&%sValue : null" % (variable, pointed, variable)
            add("in " + kind)
            pinned = pin(kind, variable, "&%s" % variable)
            return pointed + pinned

        outputs, skipped = [], set()
        for i, (n, t, _) in enumerate(parameters):
            direction, doc = docs.get(n, ("", ""))
            if n in skipped or t.base == "sr_allocator_t":
                continue
            if (name, n) in DROPPED:
                call.append("null")
                continue
            following = parameters[i + 1][0] if i + 1 < len(parameters) else ""
            if owner == "Node" and n == "world" and t.base == "sr_3d_world_t":
                call.append("world.live")
                continue
            is_receiver = not receiver_seen and (t.base == NODE if owner == "Node" else t.stars == 1 and self.cs_name(t.base) == owner)
            if is_receiver:
                receiver_seen = True
                if direction == "[out]":
                    # It is made, not changed: a constructor, or a static method that returns it.
                    static = True
                    before.append("%s made;" % owner)
                    call.append("&made")
                    result, after = owner, "made"
                elif owner == "Node":
                    call.append("handle")
                elif t.base in OBJECTS:
                    call.append("live")
                else:
                    fixed.append("fixed (%s* self = &this)" % owner)
                    call.append("self")
                    readonly = t.const
                continue
            if n in ("flags", "checked") and t.base in ("uint16_t", "uint32_t"):
                enum = FLAG_PARAMETERS.get(name, "Draw")
                shown[n] = "flags"
                optional.append("%s flags = default" % enum)
                call.append("(%s)flags" % SCALARS[t.base])
                continue
            if n == "length" and following == "text":
                required.append("ReadOnlySpan<char> text")
                shown["text"] = "text"
                before.append("Span<byte> textBytes = text.Length <= Library.StackSize ? stackalloc byte[Library.StackSize] : new byte[text.Length];")
                before.append("Library.Latin1(text, textBytes);")
                call += ["(uint)text.Length", pin("byte", "text", "textBytes")]
                skipped.add("text")
                continue
            span = next((v for (array, count), v in SPANS.items() if n == array), None)
            if span:
                element, each = span
                required.append("ReadOnlySpan<%s> %s" % (element, camel(n)))
                shown[n] = camel(n)
                pinned = pin(element, camel(n), camel(n))
                length = "%s.Length%s" % (camel(n), " * %d" % each if each != 1 else "")
                if following == "count":
                    call += ["(%s*)%s" % (self.native_type(Type(t.base)), pinned) if element == "Point" else pinned,
                             "Library.Ushort(%s, nameof(%s))" % (length, camel(n))]
                    skipped.add("count")
                else:
                    call.append(pinned)
                    counted = "(uint)%s" % length
                continue
            if t.base.endswith("_args_t"):
                first = self.h.positional.get(name)
                fills = []
                for field, ft, fdoc in self.h.structs[t.base]:
                    if ft.base == "sr_allocator_t" or field == "run":
                        continue
                    if field == "count":
                        fills.append("count = %s" % counted)
                        continue
                    value = argument(field, ft, fdoc, "", c_field=True, struct=t.base, is_optional=field != first)
                    fills.append("%s = %s" % ("@" + field if field in KEYWORDS else field, value))
                before_args.append("var args = new Native.%s { %s };" % (t.base, ", ".join(fills)))
                call.append("&args")
                continue
            call.append(argument(n, t, doc, direction))

        # What it returns.
        returns = f["returns"]
        invoke = "Native.%s(%s)" % (name, ", ".join(call))
        body_result = None
        if after is None and not (returns.base == "void" and returns.stars == 0):
            if name in RETURNED_ENUMS:
                result, body_result = RETURNED_ENUMS[name], "(%s)%s" % (RETURNED_ENUMS[name], invoke)
            elif returns.base == NODE:
                result, body_result = "Node", "new Node(%s, %s)" % ("world" if owner == "Node" else "this", invoke)
            elif returns.stars == 1 and returns.base == "char":
                result, body_result = "string", "Library.Text(%s)" % invoke
            elif returns.stars == 1 and returns.base in OBJECTS:
                result, body_result = OBJECTS[returns.base], "SR.%s.Of(%s)" % (OBJECTS[returns.base], invoke)
            elif returns.stars == 1 and returns.base in self.public:
                kind = "Ref<%s>" % self.cs_name(returns.base)
                result, body_result = kind, "new %s(%s)" % (kind, invoke)
            elif returns.stars == 0 and (returns.base in SCALARS or returns.base in self.h.structs):
                kind = SCALARS.get(returns.base) or self.cs_name(returns.base)
                result, body_result = WIDENED.get(kind, kind), invoke
            else:
                self.error("%s: no rule for what it returns, %s" % (name, returns.text))
        parameters_text = ", ".join(required + optional)
        flags_last = [p for p in optional if p.endswith(" flags = default")]
        if flags_last:
            parameters_text = ", ".join(required + [p for p in optional if p not in flags_last] + flags_last)

        doc = self.docs.comment(f["doc"], "\t\t", {n: v for n, v in shown.items()}, result is not None and short != "new")
        # The optional arguments' docs are their fields'.
        for n, t, _ in parameters:
            if t.base.endswith("_args_t"):
                for field, _, fdoc in self.h.structs[t.base]:
                    if field in shown:
                        text = " ".join(self.docs.paragraphs(re.sub(r": sr_\w+\(\)'s last positional argument", "", fdoc), shown))
                        doc += "".join("\t\t/// %s\n" % line for line in self.docs.wrap("param", ' name="%s"' % shown[field].lstrip("@"), text))
        lines = [doc]
        tabs = "\t\t\t"
        if short == "destroy" or short == "unload":
            lines.append("\t\tpublic void Dispose()\n\t\t{\n\t\t\tvar disposed = native;\n\t\t\tnative = null;\n")
            lines.append("\t\t\tif (!Library.Disposing(disposed, \"%s\")) { return; }\n" % owner)
            lines.append("\t\t\ttry { Native.sr_unity_draw_queued(); }\n\t\t\tfinally { Native.%s(disposed); }\n\t\t}\n\n" % name)
            return owner, "".join(lines)
        statement = after
        if short == "new":
            head = "public %s(%s)" % (owner, parameters_text)
            if after is None:
                invoke = "native = Library.Created(%s, \"%s\")" % (invoke, owner)
            result = body_result = None
        else:
            receiver = receiver_seen and not static
            modifiers = "public " + ("static " if not receiver else "readonly " if owner not in ("Fixed",) and (readonly or owner in OBJECTS.values()) else "")
            head = "%s%s %s(%s)" % (modifiers, result or "void", short, parameters_text)
            if short == "Bitmap":
                body_result = "Of(Library.Created(%s, \"Backbuffer\"))" % invoke
        lines.append("\t\t%s\n\t\t{\n" % head)
        for line in before + ([] if fixed else before_args):
            lines.append(tabs + line + "\n")
        depth = tabs
        for line in fixed:
            lines.append(depth + line + "\n")
        if fixed:
            lines.append(tabs + "{\n")
            depth = tabs + "\t"
            for line in before_args:
                lines.append(depth + line + "\n")
        if short == "new" and after is not None:
            lines.append(depth + invoke + ";\n" + depth + "this = made;\n")
        elif statement is not None:
            lines.append(depth + invoke + ";\n" + depth + "return " + statement + ";\n")
        elif body_result is not None and outputs:
            lines.append(depth + "var returned = " + body_result + ";\n" + "".join(depth + o + "\n" for o in outputs) + depth + "return returned;\n")
        elif body_result is not None:
            lines.append(depth + "return " + body_result + ";\n")
        else:
            lines.append(depth + invoke + ";\n" + "".join(depth + o + "\n" for o in outputs))
        if fixed:
            lines.append(tabs + "}\n")
        lines.append("\t\t}\n\n")
        return owner, "".join(lines)

    def object(self, name):
        """What every object has, and its fields that callers use."""
        cs = OBJECTS[name]
        lines = ["\t\t/// <summary>What it is in C, for Native's functions.</summary>\n\t\tpublic Native.%s* native;\n\n" % name]
        lines.append("\t\t/// <summary>One of Native's as an object. It is whoever made it that disposes of it.</summary>\n")
        lines.append("\t\tpublic static %s Of(Native.%s* native) => new () { native = native };\n\n" % (cs, name))
        lines.append("\t\t/// <summary>Whether there is one: not for default, nor once this was disposed of.</summary>\n\t\tpublic readonly bool exists => native != null;\n\n")
        lines.append("\t\tinternal readonly Native.%s* live => Library.Live(native, \"%s\");\n" % (name, cs))
        lines.append("\t\tinternal readonly Native.%s* liveOrNull => native == null ? null : live;\n\n" % name)
        lines.append(self.equality(cs, "native == other.native", "((IntPtr)native).GetHashCode()"))
        lines.append(self.properties(name))
        return "".join(lines)

    @staticmethod
    def equality(cs, equal, hashed):
        return ("\t\tpublic readonly bool Equals(%s other) => %s;\n\t\tpublic override readonly bool Equals(object other) => other is %s same && Equals(same);\n"
                "\t\tpublic override readonly int GetHashCode() => %s;\n\t\tpublic static bool operator ==(%s a, %s b) => a.Equals(b);\n"
                "\t\tpublic static bool operator !=(%s a, %s b) => !a.Equals(b);\n\n") % (cs, equal, cs, hashed, cs, cs, cs, cs)

    def properties(self, name):
        if name not in self.h.structs:
            return ""
        lines, table = [], PROPERTIES[name]
        for field in table:
            if field not in [n for n, _, _ in self.h.structs[name]]:
                self.error("PROPERTIES has %s.%s, which there isn't" % (name, field))
        world = "world" if name == "sr_3d_world_node_t" else "this"
        for _, kind, c_field, t, doc in self.fields_of(name):
            mode = table[c_field] if c_field in table else None if doc.startswith("Internal") else "get" if re.match(r"To read|.*Read-only", doc) else "ref"
            if mode is None:
                continue
            property_name = PROPERTY_NAMES.get("%s.%s" % (name, c_field)) or camel(c_field)
            lines.append(self.docs.comment(re.sub(r"^To read: (\w)", lambda m: m.group(1).upper(), doc), "\t\t"))
            if t.base == NODE:
                if mode == "get":
                    lines.append("\t\tpublic readonly Node %s => new Node(%s, live->%s);\n\n" % (property_name, world, c_field))
                else:
                    lines.append("\t\tpublic readonly Node %s\n\t\t{\n\t\t\tget => new Node(%s, live->%s);\n\t\t\tset => live->%s = value.HandleIn(%s);\n\t\t}\n\n" % (
                        property_name, world, c_field, c_field, world))
            elif mode == "get" and kind in WIDENED:
                lines.append("\t\tpublic readonly int %s => live->%s;\n\n" % (property_name, c_field))
            elif mode == "get" and (t.base in self.h.structs and t.stars == 0):
                lines.append("\t\tpublic readonly ref readonly %s %s => ref live->%s;\n\n" % (kind, property_name, c_field))
            elif mode == "get":
                lines.append("\t\tpublic readonly %s %s => live->%s;\n\n" % (kind, property_name, c_field))
            else:
                lines.append("\t\tpublic readonly ref %s %s => ref live->%s;\n\n" % (kind, property_name, c_field))
        return "".join(lines)

    def methods_file(self):
        methods, seen = {}, set()
        for f in self.exported:
            name = f["name"]
            if name in HAND or f["inline"] or NATIVE_ONLY.match(name):
                continue
            owner, text = self.method(f)
            head = re.search(r"public [^\n]*", text).group(0)
            if (owner, head) in seen:
                self.error("two methods of %s are: %s" % (owner, head))
            seen.add((owner, head))
            methods.setdefault(owner, []).append(text)
        out = [HEAD, "using System;\n\nnamespace SR\n{\n"]
        for name, cs in OBJECTS.items():
            out.append(self.docs.comment(self.h.doc_of_type(name), "\t"))
            out.append("\tpublic unsafe partial struct %s : IDisposable, IEquatable<%s>\n\t{\n" % (cs, cs))
            out.append(self.object(name))
            out += methods.pop(cs, [])
            out.append("\t}\n\n")
        out.append("\tpublic unsafe partial struct Node : IEquatable<Node>\n\t{\n")
        out.append(self.equality("Node", "handle == other.handle && world == other.world", "(int)handle"))
        out.append(self.properties("sr_3d_world_node_t"))
        out += methods.pop("Node")
        out.append("\t}\n\n")
        for owner, texts in methods.items():
            out.append("\tpublic unsafe partial struct %s\n\t{\n" % owner)
            out += texts
            out.append("\t}\n\n")
        return self.finish(out)

    # The rest ---------------------------------------------------------------------------

    def laid_out(self):
        return self.public + self.raw

    def layouts_file(self):
        out = [HEAD, "using System.Collections.Generic;\n\nnamespace SR\n{\n",
               "\t/// <summary>Each struct's size and then its fields' offsets, as C# lays them out, for BindingsCheck.cs.</summary>\n",
               "\tinternal static unsafe class Layouts\n\t{\n\t\tpublic static List<(string, uint)> Get()\n\t\t{\n\t\t\tvar found = new List<(string, uint)>();\n"]
        for name in self.laid_out():
            cs = self.cs_name(name) if name in self.public else "Native." + name
            out.append("\t\t\t{\n\t\t\t\t%s at;\n\t\t\t\tfound.Add((\"%s\", (uint)sizeof(%s)));\n" % (cs, name, cs))
            for field, _, c_field, _, _ in self.fields_of(name):
                out.append("\t\t\t\tfound.Add((\"%s.%s\", (uint)((byte*)&at.%s - (byte*)&at)));\n" % (name, c_field, field))
            out.append("\t\t\t}\n")
        out.append("\t\t\treturn found;\n\t\t}\n\t}\n")
        return self.finish(out)

    @staticmethod
    def declared(t, name):
        """A name with its type, as C declares it."""
        return t.text + ("" if t.text.endswith("*") else " ") + name

    def exports_file(self):
        out = [HEAD, "#include <stddef.h>\n#include \"sr_unity.h\"\n\n"]
        for f in self.exported:
            name, returns = f["name"], f["returns"]
            has_result = not (returns.base == "void" and returns.stars == 0)
            parameters, arguments, before = [], [], []
            if has_result:
                parameters.append("%s* sr_result" % ("uint8_t" if returns.base == "bool" and returns.stars == 0 else returns.text))
            for p, t in f["parameters"]:
                if t.base == "sr_allocator_t" and t.stars == 0:
                    arguments.append("sr_unity_allocator")
                elif t.stars == 0 and t.base == "sr_handle_t":
                    parameters.append("void* %s" % p)
                    arguments.append("(sr_handle_t){ .ptr = %s }" % p)
                elif t.stars == 0 and t.base in self.h.structs:
                    parameters.append("const %s* %s" % (t.base, p))
                    allocators = [n for n, ft, _ in self.h.structs[t.base] if ft.base == "sr_allocator_t" and ft.stars == 0]
                    if allocators:
                        before.append("%s sr_%s = *%s;" % (t.base, p, p))
                        before += ["sr_%s.%s = sr_unity_allocator;" % (p, a) for a in allocators]
                        arguments.append("sr_" + p)
                    else:
                        arguments.append("*" + p)
                elif t.stars == 0 and t.base == "bool":
                    parameters.append("uint8_t %s" % p)
                    arguments.append("%s != 0" % p)
                else:
                    parameters.append(self.declared(t, p))
                    arguments.append(p)
            called = EXPORTED_AS.get(name, name)
            if f["inline"]:
                # Inlined into what calls SR_UNITY_SET_JUMP(), its locals would be there, and GCC warns of those that change.
                called = "noinline_" + name
                out.append("static SR_NOINLINE %s(%s)\n{\n    %s%s(%s);\n}\n\n" % (
                    self.declared(returns, called), ", ".join(self.declared(t, p) for p, t in f["parameters"]) or "void",
                    "return " if has_result else "", name, ", ".join(p for p, _ in f["parameters"])))
            out.append("static uint8_t bound_%s(%s)\n{\n    SR_UNITY_ENTER();\n" % (name, ", ".join(parameters) or "void"))
            out += ["    %s\n" % line for line in before]
            out.append("    %s%s(%s);\n    SR_UNITY_LEAVE();\n}\n\n" % ("*sr_result = " if has_result else "", called, ", ".join(arguments)))
        out.append("static const sr_unity_function_t functions[] =\n{\n")
        out += ["    (sr_unity_function_t)bound_%s,\n" % f["name"] for f in self.exported]
        out.append("};\n\nstatic const uint32_t layouts[] =\n{\n")
        for name in self.laid_out():
            offsets = ["offsetof(%s, %s)" % (name, c_field) for _, _, c_field, _, _ in self.fields_of(name)]
            out.append("    sizeof(%s),\n" % name)
            out += ["    %s,\n" % o for o in offsets]
        out.append("};\n\nconst sr_unity_library_t* sr_unity_library(void)\n{\n")
        out.append("    static const sr_unity_library_t library = { 0x%08xu, sizeof(functions) / sizeof(*functions), functions,\n"
                   "        sizeof(layouts) / sizeof(*layouts), layouts };\n    return &library;\n}\n" % self.hash())
        return "".join(out)

    @staticmethod
    def finish(out):
        text = "".join(out)
        text = re.sub(r"\n\n(\t*\})", r"\n\1", text)
        return text.rstrip("\n") + "\n}\n"

    def check_hand(self):
        """Every method that HAND leaves to be written has been."""
        written = ""
        for name in sorted(os.listdir(RUNTIME)):
            if name.endswith(".cs"):
                with open(os.path.join(RUNTIME, name)) as f:
                    written += f.read()
        for name in sorted(HAND):
            if "Native.%s(" % HAND_CALLS.get(name, name) not in written:
                self.error("%s has no method: nothing in package/Runtime calls Native.%s()" % (name, HAND_CALLS.get(name, name)))
        for name in list(HAND) + list(METHODS) + list(UNBOUND_FUNCTIONS) + list(EXPORTED_AS):
            if name not in self.h.functions:
                self.error("there is no %s, which a table names" % name)


def for_both(name, xrgb8888, rgb565):
    """One file of what was made for each pixel format, with the lines that differ between #if and #endif."""
    ours, theirs = xrgb8888.split("\n"), rgb565.split("\n")
    if len(ours) != len(theirs):
        raise BindingError("%s has more in one pixel format than in the other: leave out what only one declares (UNBOUND_FUNCTIONS)" % name)
    condition = "defined(SR_PIXEL_RGB565)" if name.endswith(".c") else "SR_PIXEL_RGB565"
    lines = []
    for differ, pairs in itertools.groupby(zip(ours, theirs), lambda pair: pair[0] != pair[1]):
        pairs = list(pairs)
        if differ:
            lines += ["#if " + condition] + [theirs for _, theirs in pairs] + ["#else"] + [ours for ours, _ in pairs] + ["#endif"]
        else:
            lines += [ours for ours, _ in pairs]
    return "\n".join(lines)


def manifest(headers):
    """The package's package.json, with the library's version."""
    with open(MANIFEST) as f:
        text = f.read()
    version = ".".join(str(headers.constants["SR_BACKBUFFER_VERSION_" + part][0]) for part in ("MAJOR", "MINOR", "PATCH"))
    text, found = re.subn(r'("version": ")[^"]*', r"\g<1>" + version, text)
    if found != 1:
        raise BindingError("%s has %d versions, not one" % (os.path.relpath(MANIFEST, REPO), found))
    return text


def main():
    if sys.argv[1:] not in ([], ["--check"]):
        sys.exit(__doc__)
    try:
        with concurrent.futures.ThreadPoolExecutor() as pool:   # Each waits for clang.
            formats = [Bindings(headers) for headers in pool.map(Headers, ("SR_PIXEL_XRGB8888", "SR_PIXEL_RGB565"))]
        package, native = os.path.join(RUNTIME, "Generated"), os.path.join(HERE, "generated")
        files = {}
        for folder, name, make in ((package, "Native.cs", Bindings.native_file), (package, "Types.cs", Bindings.types_file),
                                   (package, "Methods.cs", Bindings.methods_file), (native, "exports.c", Bindings.exports_file),
                                   (native, "Layouts.cs", Bindings.layouts_file)):
            files[os.path.join(folder, name)] = for_both(name, *[make(bindings) for bindings in formats])
        files[MANIFEST] = manifest(formats[0].h)
    except BindingError as e:
        sys.exit("make_bindings.py: %s" % e)
    stale = []
    for path, text in files.items():
        old = None
        if os.path.exists(path):
            with open(path) as f:
                old = f.read()
        if old == text:
            continue
        stale.append(os.path.relpath(path, REPO))
        if sys.argv[1:] == []:
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "w") as f:
                f.write(text)
    if stale and sys.argv[1:] == ["--check"]:
        sys.exit("make_bindings.py: the headers have changed since %s: run unity_exporter/native/make_bindings.py" % ", ".join(stale))
    bindings = formats[1]   # RGB565's: it has a function more, which a table names.
    try:
        bindings.check_hand()
    except BindingError as e:
        sys.exit("make_bindings.py: %s" % e)
    counts = "%d functions, %d structs" % (len(bindings.exported), len(bindings.laid_out()))
    print("%s bound%s" % (counts, "; wrote " + ", ".join(stale) if stale else ", unchanged"))


if __name__ == "__main__":
    sys.stdout.reconfigure(line_buffering=True)
    main()
