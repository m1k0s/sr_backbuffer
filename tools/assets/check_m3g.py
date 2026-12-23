#!/usr/bin/env python3
"""Checks m3g_to_header.py's choices for blending on small synthetic textures and appearances:

    tools/assets/check_m3g.py

- Which textures become opaque, keyed or alpha pixmaps (texture_kind() in m3g_to_header.py), by their
  alpha, the alpha threshold and whether their appearance blends.
- What a material gets from M3G's blending: transparency from a Material's diffuse alpha, the
  vertex colours' and a node's alpha factor, SR_3D_BLEND_ADD from BLEND_ALPHA_ADD.
- An alpha pixmap's texels: premultiplied, alpha 0 black, and error-diffused in 565 so that a
  flat area keeps its 8-bit colour on average.
- What a Sprite3D becomes: its crop as a sheet of its image's texture, or past the image's edge or
  mirrored as an image of its own, cut out outside; its size from its node's scale; its
  compositing; an alpha factor in its texels' alpha; and none for what M3G doesn't draw.
- What a scene's nodes become: placements that multiply back to the node's transform, a shear split
  in two; ids hashed from the authoring tool's names; flags, scope and fade; sprites placed and
  shared, their alpha factor the fade rather than their texels'; cameras, lights, the
  background's crop, repeat and colour, and fog; layers on materials.
- What a scene's node animation becomes: channels of what changes, each node placed as it is at time
  0, which played as sr_3d_scene.h plays them come within the tolerance of M3G's values at every
  sample; held visibility, fades, scales never 0, groups folded above a moving node, and the
  animation that poses each skin.
- What a file's AnimationControllers become: those over the same nodes' properties named clips,
  each on its own timeline and played alone, one animation on the nodes' common ancestor, which
  poses their skins; the others a clip each.
- What animated Materials and Texture2Ds become: channels of the submeshes that they are on, which
  played put each texture coordinate and colour where M3G does, through jumps and repeats taken off
  the coordinates; the groups and the nodes that they are played on.

Prints each failure, and exits 1 if there was one. Python's standard library only.
"""

import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import m3g_to_header as m3g  # noqa: E402

failures = []


def check(condition, what):
    if not condition:
        failures.append(what)
        print(f"FAILED: {what}")


def check_kinds():
    graded = [0, 64, 128, 255]
    binary = [0, 255, 255, 0]
    cases = [
        # alphas, threshold, blends, kind
        ([], 0, True, "opaque"),                # An image without alpha.
        ([255, 255], 0, True, "opaque"),
        ([255, 255], 128, False, "opaque"),
        (binary, 0, True, "keyed"),             # Blends, but a key does: no read of what's behind.
        (binary, 0, False, "opaque"),           # No blending, no alpha test: M3G ignores alpha.
        (binary, 128, False, "keyed"),
        (graded, 0, True, "alpha"),
        (graded, 100, True, "alpha"),           # 64 cut out, 128 still graded.
        ([0, 50, 255], 60, True, "keyed"),      # The alpha test leaves 0 and 255.
        (graded, 0, False, "opaque"),
        (graded, 100, False, "keyed"),          # Keyed at M3G's threshold, as before.
    ]
    for alphas, threshold, blends, kind in cases:
        got = m3g.texture_kind(alphas, threshold, blends)
        check(got == kind, f"texture_kind({alphas}, {threshold}, {blends}) is {got}, not {kind}")


def converter():
    """A Converter with no file, its warnings collected."""
    c = m3g.Converter.__new__(m3g.Converter)
    c.name = "check"
    c.notes = []
    c.warn = c.notes.append
    c.ambient_lit = True
    c.textures, c.texture_text, c.materials, c.material_text = {}, [], {}, []
    c.crops, c.sheets, c.sheet_text = {}, {}, []
    c.top = m3g.identity()
    c.scene = False
    c.surface_group, c.surface_samples, c.texture_motions = {}, {}, {}
    return c


def objects(blending=m3g.BLEND_REPLACE, threshold=0, alphas=None, function=m3g.FUNC_MODULATE, diffuse_alpha=255, lit=True):
    """An appearance's objects: [None, appearance, compositing mode, material, texture, image], the
    image 2 by 2 RGBA of the alphas given, or none for alphas None."""
    o = [None]
    o.append({"kind": m3g.APPEARANCE, "layer": 0, "compositing_mode": 2, "fog": 0, "polygon_mode": 0,
              "material": 3 if lit else 0, "textures": [4] if alphas is not None else []})
    o.append({"kind": m3g.COMPOSITING_MODE, "depth_test": 1, "depth_write": 1, "color_write": 1, "blending": blending,
              "alpha_threshold": threshold, "depth_offset_factor": 0.0, "depth_offset_units": 0.0})
    o.append({"kind": m3g.MATERIAL, "ambient": (255, 255, 255), "diffuse": (200, 100, 50, diffuse_alpha),
              "emissive": (0, 0, 0), "specular": (0, 0, 0), "shininess": 0.0, "tracking": 0})
    o.append({"kind": m3g.TEXTURE2D, "image": 5, "blending": function, "wrap_s": 0, "wrap_t": 0, "transform": m3g.identity()})
    pixels = bytes(v for a in (alphas or [255] * 4) for v in (255, 128, 0, a))
    o.append({"kind": m3g.IMAGE2D, "format": m3g.IMAGE_RGBA, "width": 2, "height": 2, "palette": b"", "pixels": pixels})
    return o


def material(c, objs, **kwargs):
    """The material's C text, and whether it blends."""
    name, _, _, blended = c.material(objs, objs[1], True, "vertex", **kwargs)
    text = next(t for t in c.material_text if f" {name} = " in t)
    return text, blended


def transparency(text):
    found = re.search(r"\.transparency = SR_FLOAT_TO_FIXED\(([-0-9.e]+)\)", text)
    return float(found.group(1)) if found else 0.0


def check_materials():
    c = converter()
    text, blended = material(c, objects(m3g.BLEND_ALPHA, alphas=[0, 64, 128, 255]))
    check(blended and "sr_backbuffer_type_alpha" in c.texture_text[-1], "BLEND_ALPHA with graded texture alpha: an alpha pixmap")
    check(transparency(text) == 0.0, "an opaque material's transparency is 0")

    text, blended = material(c, objects(m3g.BLEND_ALPHA, alphas=[0, 255, 255, 0]))
    check(not blended and "sr_backbuffer_type_keyed" in c.texture_text[-1], "BLEND_ALPHA with 0 and 255 alone: keyed, not blended")

    text, blended = material(c, objects(m3g.BLEND_REPLACE, alphas=[0, 64, 128, 255]))
    check(not blended and "sr_backbuffer_type_alpha" not in c.texture_text[-1] and "keyed" not in c.texture_text[-1],
          "BLEND_REPLACE without a threshold: opaque")

    text, blended = material(c, objects(m3g.BLEND_REPLACE, threshold=100, alphas=[0, 64, 128, 255]))
    check(not blended and "sr_backbuffer_type_keyed" in c.texture_text[-1], "BLEND_REPLACE with a threshold: keyed")

    text, blended = material(c, objects(m3g.BLEND_ALPHA, diffuse_alpha=128))
    check(blended and abs(transparency(text) - (1 - 128 / 255)) < 1e-3, f"diffuse alpha 128: transparency {transparency(text)}")

    text, blended = material(c, objects(m3g.BLEND_REPLACE, diffuse_alpha=128))
    check(not blended and transparency(text) == 0.0, "diffuse alpha without blending: opaque")

    text, blended = material(c, objects(m3g.BLEND_ALPHA, diffuse_alpha=128), alpha_factor=0.5)
    check(abs(transparency(text) - (1 - 64 / 255)) < 1e-3, f"diffuse alpha 128, alpha factor 0.5: transparency {transparency(text)}")

    text, blended = material(c, objects(m3g.BLEND_ALPHA, alphas=[0, 64, 128, 255], function=m3g.FUNC_REPLACE, diffuse_alpha=128))
    check(transparency(text) == 0.0, "a replacing texture's alpha replaces the material's")

    text, blended = material(c, objects(m3g.BLEND_ALPHA, alphas=[0, 64, 128, 255], diffuse_alpha=128))
    check(abs(transparency(text) - (1 - 128 / 255)) < 1e-3, "a modulating texture's alpha and the material's multiply")

    text, blended = material(c, objects(m3g.BLEND_ALPHA_ADD))
    check(blended and "SR_3D_BLEND_ADD" in text, "BLEND_ALPHA_ADD: SR_3D_BLEND_ADD")

    text, blended = material(c, objects(m3g.BLEND_ALPHA, lit=False), vertex_alpha=51)
    check(abs(transparency(text) - 0.8) < 1e-3, f"unlit, vertex colours' alpha 51: transparency {transparency(text)}")

    c.notes.clear()
    text, blended = material(c, objects(m3g.BLEND_ALPHA, lit=False), vertex_alpha=None)
    check(transparency(text) == 0.0 and "vertex colours' alpha dropped" in c.notes, "varying vertex alpha: dropped, and said")


def check_lighting():
    dropped = "ambient colours other than the diffuse dropped: the ambient light takes the diffuse"

    def lit(**changes):
        c = converter()
        o = objects(alphas=changes.pop("alphas", None))
        o[3].update(changes)
        text, _ = material(c, o)
        found = re.search(r"\.emissive = \{ (.*?) \}", text).group(1)
        return [float(v) for v in re.findall(r"\(([-0-9.e]+)\)", found)] or [0.0] * 3, dropped in c.notes

    check(lit() == ([0.0, 0.0, 0.0], True), f"an ambient colour isn't baked, and is said to be dropped: {lit()}")
    check(not lit(ambient=(200, 100, 50))[1], "an ambient colour that is the diffuse is kept, and nothing said")
    check(not lit(tracking=1)[1], "with colour tracking, the vertex colours are both")
    emissive, _ = lit(emissive=(51, 51, 51))
    check(all(abs(v - 0.2) < 1e-3 for v in emissive), f"an emissive colour: {emissive}")
    # Textured, the mesh colour is the diffuse, which multiplies the emissive too.
    emissive, _ = lit(emissive=(50, 50, 50), alphas=[255] * 4)
    check(all(abs(v - e) < 1e-3 for v, e in zip(emissive, (0.25, 0.5, 1.0))), f"a textured material's emissive colour: {emissive}")


def texels(text, condition):
    """The texel values of an alpha pixmap's C under one pixel format's #if."""
    block = text.split(condition, 1)[1].split("#e", 1)[0]
    return [int(v, 16) for v in re.findall(r"0x([0-9a-f]+)", block)]


def check_texels():
    w = h = 16
    # Straight colour (200, 100, 50) at alpha 128, and one texel of alpha 0.
    straight = [(200, 100, 50, 128)] * (w * h)
    straight[5] = (255, 255, 255, 0)
    text = m3g.alpha_pixmap_text("t", w, h, straight)
    xrgb = texels(text, "#if defined(SR_PIXEL_XRGB8888)")
    plain = texels(text, "#elif defined(SR_PIXEL_RGB565)")
    swapped = texels(text, "#else // SR_PIXEL_RGB565_SWAPPED")
    expected = tuple((c * 128 + 127) // 255 for c in (200, 100, 50))
    check(xrgb[0] == (128 << 24) | (expected[0] << 16) | (expected[1] << 8) | expected[2], f"XRGB8888 texel {xrgb[0]:08x}")
    check(xrgb[5] == 0 and plain[5] == 0 and swapped[5] == 0, "a texel of alpha 0 is 0")
    check(all(p >> 16 == 128 for i, p in enumerate(plain) if i != 5), "565 texels keep alpha 128 above the colour")
    check(all(s == (p & 0xff0000) | ((p & 0xff) << 8) | ((p >> 8) & 0xff) for p, s in zip(plain, swapped)),
          "swapped texels are the 565 ones with the colour's bytes swapped")
    # Diffused, the 565 colours average to the 8-bit ones.
    for channel, (shift, bits) in enumerate(((11, 5), (5, 6), (0, 5))):
        values = [m3g.expand565((p >> shift) & ((1 << bits) - 1), bits) for i, p in enumerate(plain) if i != 5]
        mean = sum(values) / len(values)
        check(abs(mean - expected[channel]) < 0.75, f"channel {channel}: diffused mean {mean:.2f}, not {expected[channel]}")


def sprite_objects(blending=m3g.BLEND_REPLACE, threshold=0, crop=(0, 0, 4, 2), scaled=True, scale=(1.0, 1.0, 1.0),
                   alpha_factor=255, appearance=True, depth_write=1):
    """A Sprite3D's objects: [None, sprite, appearance, compositing mode, image], the image 4 by 2
    RGBA, texel i of red i * 10 and alpha 0 for i 1, 128 for i 2, else 255."""
    sprite = {"kind": m3g.SPRITE3D, "user_id": 0, "tracks": [], "rendering": 1, "alpha_factor": alpha_factor,
              "translation": (0.0, 0.0, 0.0), "scale": scale, "orientation": None, "matrix": None,
              "image": 4, "appearance": 2 if appearance else 0, "scaled": scaled, "crop": crop}
    transform = m3g.identity()
    transform[0], transform[5], transform[10] = scale
    sprite["transform"] = transform
    o = [None, sprite]
    o.append({"kind": m3g.APPEARANCE, "layer": 0, "compositing_mode": 3, "fog": 0, "polygon_mode": 0, "material": 0, "textures": []})
    o.append({"kind": m3g.COMPOSITING_MODE, "depth_test": 1, "depth_write": depth_write, "color_write": 1, "blending": blending,
              "alpha_threshold": threshold, "depth_offset_factor": 0.0, "depth_offset_units": 0.0})
    alphas = [255, 0, 128, 255, 255, 255, 255, 255]
    pixels = bytes(v for i, a in enumerate(alphas) for v in (i * 10, 0, 0, a))
    o.append({"kind": m3g.IMAGE2D, "format": m3g.IMAGE_RGBA, "width": 4, "height": 2, "palette": b"", "pixels": pixels})
    return o


def sprite(c, objs):
    """A sprite's fields, its sheet's C and its image's C, or None for none."""
    m3g.LOCAL_TRANSFORMS.clear()  # Keyed by id(), which a freed sprite's objects pass on.
    result =c.convert_sprite(objs[1], objs, [(objs[1], objs)])
    if result is None:
        return None
    _, blended, fields = result
    sheet_name = re.search(r"\.sheet = &(\w+),", fields[0]).group(1)
    sheet = next(t for t in c.sheet_text if f" {sheet_name} " in t)
    image_name = re.search(r"\.image = &(\w+),", sheet).group(1)
    image = next(t for t in c.texture_text if f"sr_backbuffer_t {image_name} " in t)
    return blended, " ".join(fields), sheet, image


def check_sprites():
    c = converter()
    _, fields, sheet, image = sprite(c, sprite_objects())
    check(".w =" not in sheet and ".width = 4," in image, "a whole-image crop: a sheet of the whole texture")
    check("SR_FLOAT_TO_FIXED(1.0), SR_FLOAT_TO_FIXED(1.0)" in fields and "SR_3D_SPRITE_CENTER" in fields,
          f"a scaled sprite of scale 1 is 1 by 1, centred: {fields}")
    _, _, sheet2, image2 = sprite(c, sprite_objects(crop=(1, 0, 2, 2)))
    check(".x = 1, .y = 0, .w = 2, .h = 2," in sheet2 and image2 == image, "a crop inside the image: a sheet of its texture")
    _, fields, _, _ = sprite(c, sprite_objects(scale=(2.0, 3.0, 1.0)))
    check("SR_FLOAT_TO_FIXED(2.0), SR_FLOAT_TO_FIXED(3.0)" in fields, f"scale 2, 3: size 2 by 3: {fields}")
    _, fields, _, _ = sprite(c, sprite_objects(scaled=False, scale=(2.0, 3.0, 1.0)))
    check("SR_FLOAT_TO_FIXED(0.0), SR_FLOAT_TO_FIXED(0.0)" in fields, "unscaled: size 0 by 0")

    # Past the image's left edge, without blending or a threshold: the outside cut out, alpha ignored inside.
    c = converter()
    _, _, sheet, image = sprite(c, sprite_objects(crop=(-1, 0, 4, 2)))
    check(".w =" not in sheet and ".width = 4," in image and "sr_backbuffer_type_keyed" in image, "a crop past the edge: an image of its own, keyed")
    xrgb = texels(image, "#if defined(SR_PIXEL_XRGB8888)")
    check(xrgb[0] == 0xff00ff and xrgb[2] == 10 << 16 and xrgb[4] == 0xff00ff, f"keyed outside the image alone: {[hex(v) for v in xrgb]}")
    # Mirrored: the crop's texels right to left.
    c = converter()
    _, _, _, image = sprite(c, sprite_objects(crop=(0, 0, -4, 2)))
    xrgb = texels(image, "#if defined(SR_PIXEL_XRGB8888)")
    check([v >> 16 for v in xrgb[:4]] == [30, 20, 10, 0], f"a negative width mirrors: {[hex(v) for v in xrgb]}")

    c = converter()
    blended, fields, _, image = sprite(c, sprite_objects(m3g.BLEND_ALPHA))
    check(blended and "sr_backbuffer_type_alpha" in image and ".compositing = 0," in fields, "BLEND_ALPHA, graded alpha: an alpha pixmap")
    blended, fields, _, _ = sprite(c, sprite_objects(m3g.BLEND_ALPHA_ADD, depth_write=0))
    check(blended and "SR_3D_DEPTH_WRITE_OFF | SR_3D_BLEND_ADD" in fields, f"BLEND_ALPHA_ADD without depth write: {fields}")
    _, _, _, image = sprite(c, sprite_objects(m3g.BLEND_ALPHA, alpha_factor=128))
    alphas = [v >> 24 for v in texels(image, "#if defined(SR_PIXEL_XRGB8888)")]
    check(alphas[:3] == [128, 0, 64], f"an alpha factor of 128 halves the texels' alpha: {alphas}")
    _, _, _, image = sprite(c, sprite_objects(alpha_factor=128))
    check("sr_backbuffer_type_alpha" not in image, "an alpha factor without blending: ignored")

    check(sprite(c, sprite_objects(appearance=False)) is None, "no appearance: not drawn")
    check(sprite(c, sprite_objects(crop=(0, 0, 0, 2))) is None, "a crop of width 0: not drawn")
    c.notes.clear()
    check(sprite(c, sprite_objects(scale=(0.0, 1.0, 1.0))) is None and "sprites scaled to nothing dropped" in c.notes,
          "scaled to nothing: dropped, and said")


def placement_matrix(translation, r, scale):
    """A placement's (translation, 3x3 rotation, scale) as a 4x4 transform: T R S."""
    m = m3g.identity()
    for i in range(3):
        for j in range(3):
            m[i * 4 + j] = r[i * 3 + j] * scale[j]
        m[i * 4 + 3] = translation[i]
    return m


def close(a, b, tolerance=1e-9):
    return all(abs(x - y) <= tolerance * max(1.0, abs(y)) for x, y in zip(a, b))


def check_placements():
    trs = m3g.multiply(m3g.multiply(m3g.identity(), m3g.rotation(30.0, (1.0, 2.0, 3.0))), m3g.identity())
    trs[3], trs[7], trs[11] = 1.0, 2.0, 3.0
    scaled = m3g.multiply(trs, [2.0, 0, 0, 0, 0, 3.0, 0, 0, 0, 0, -0.5, 0, 0, 0, 0, 1.0])
    parts = m3g.placements(scaled)
    check(len(parts) == 1 and close(placement_matrix(*parts[0]), scaled), "a scale along a rotation's axes: one placement, exact")
    check(parts[0][2][2] < 0 and m3g.determinant3(parts[0][1]) > 0, "a mirroring placement: a rotation and a negative scale")
    shear = [1.0, 0.7, 0.0, 4.0, 0.0, 1.0, 0.0, 5.0, 0.0, 0.3, 2.0, 6.0, 0.0, 0.0, 0.0, 1.0]
    for matrix, what in ((shear, "a shear"), (m3g.multiply(shear, [-1.0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 1.0]), "a mirrored shear"),
                         ([1.0, 1.0, 0, 0, 0, 0.0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 1.0], "a singular shear")):
        parts = m3g.placements(matrix)
        product = m3g.multiply(placement_matrix(*parts[0]), placement_matrix(*parts[1])) if len(parts) == 2 else None
        check(product is not None and close(product, matrix, 1e-6), f"{what}: two placements whose product is the transform")
        check(all(abs(m3g.determinant3(r) - 1.0) < 1e-9 for _, r, _ in parts), f"{what}: both rotations are rotations")
    turned = m3g.rotation(40.0, (1.0, 1.0, 0.0))
    for scale, what in (((2.0, 0.0, 3.0), "one axis"), ((0.0, 0.0, 3.0), "two axes"), ((0.0, 0.0, 0.0), "every axis")):
        flat = m3g.multiply(turned, [scale[0], 0, 0, 0, 0, scale[1], 0, 0, 0, 0, scale[2], 0, 0, 0, 0, 1.0])
        parts = m3g.placements(flat)
        check(len(parts) == 1 and close(placement_matrix(*parts[0]), flat) and abs(m3g.determinant3(parts[0][1]) - 1.0) < 1e-9,
              f"scaled to nothing along {what}: one placement, exact")
    q = m3g.matrix_quaternion([r for i in range(3) for r in m3g.rotation(90.0, (0.0, 1.0, 0.0))[i * 4:i * 4 + 3]])
    check(close(q, (0.0, 2 ** -0.5, 0.0, 2 ** -0.5)), f"90 degrees about y: {q}")


def check_names():
    check(m3g.assets_hash(b"gate") == 0x1660eb12 and m3g.assets_hash(b"hand") == 0xc4ba2f20, "assets_hash is sr_assets_hash")
    header = {"kind": m3g.HEADER, "authoring": b"Swerve\n<SwerveAuthor2NameTable>\n421721094 RootNode\n7 Box \"1\"\n</SwerveAuthor2NameTable>\n"}
    names = m3g.name_table([None, header])
    check(names == {421721094: b"RootNode", 7: b'Box "1"'}, f"the name table: {names}")
    check(m3g.name_table([None, {"kind": m3g.HEADER, "authoring": b"Jester"}]) == {}, "no name table: no names")
    quoted = m3g.c_string(b'a"\\\xe9')
    check(quoted == '"a\\"\\\\\\351"', f"a name as C: {quoted}")


def scene_converter():
    """A converter ready to add nodes to, with no file."""
    c = converter()
    c.scene, c.scale, c.upper = True, 1.0, "CHECK"
    c.objects = [None]
    c.names = {5: b"Door"}
    c.node_defines = {}
    c.nodes, c.node_names, c.node_of, c.seen = ["{ .kind = SR_3D_NODE_KIND_GROUP },"], {}, {}, set()
    c.sprites, c.sprite_names, c.sprite_text, c.sprite_ids = {}, [], [], {}
    c.cameras, c.lights, c.fogs, c.sheared, c.posed_skins = [], [], {}, 0, []
    c.clip_groups, c.group_of, c.node_info, c.channel_nodes = [], {}, [(None, m3g.identity(), None)], []
    c.fold, c.folded, c.bone_ids = False, 0, set()
    c.mesh_ids, c.mesh_of_text, c.scene_meshes, c.mesh_text, c.mesh_names = {}, {}, [], [], []
    return c


def node(kind=m3g.GROUP, **fields):
    o = {"kind": kind, "user_id": 0, "tracks": [], "rendering": 1, "picking": 1, "alpha_factor": 255, "scope": 0xffffffff,
         "translation": (0.0, 0.0, 0.0), "scale": (1.0, 1.0, 1.0), "orientation": None, "matrix": None, "transform": m3g.identity(),
         "children": [], "refs": []}
    o.update(fields)
    return o


def check_nodes():
    c = scene_converter()
    door = node(user_id=5, alpha_factor=64, rendering=0, translation=(1.0, 0.0, 0.0))
    unnamed = node(user_id=9, picking=0)
    camera = node(m3g.CAMERA, projection=m3g.PROJECTION_PERSPECTIVE, fovy=60.0, near=0.0, far=100.0, scope=6)
    spot = node(m3g.LIGHT, mode=m3g.LIGHT_SPOT, color=(255, 128, 0), intensity=2.0, attenuation=(1.0, 0.5, 0.25), spot_angle=30.0, spot_exponent=2.0)
    nothing = node(scope=0)
    sheared = node(matrix=[1.0, 0.5, 0, 0, 0, 1.0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 1.0], children=[7])
    sheared["transform"] = sheared["matrix"]
    c.objects = [None, door, unnamed, camera, spot, nothing, sheared, node(user_id=5)]
    for i in range(1, 7):
        c.add_node(i, c.objects, 0, [])
    text = c.nodes
    check(".id = 0x%08xu" % m3g.assets_hash(b"Door") in text[1] and "SR_3D_NODE_HIDDEN" in text[1] and ".fade = 191" in text[1],
          f"a named, hidden, faded node: {text[1]}")
    check(".position = { SR_FLOAT_TO_FIXED(1.0)" in text[1], f"its translation: {text[1]}")
    check(".id = 0x%08xu" % m3g.assets_hash(b"id9") in text[2] and "SR_3D_NODE_UNPICKABLE" in text[2], f"an unnamed id, unpickable: {text[2]}")
    check(c.node_names == {b"Door": m3g.assets_hash(b"Door"), b"id9": m3g.assets_hash(b"id9")}, f"the names: {c.node_names}")
    check("SR_3D_NODE_KIND_CAMERA" in text[3] and ".scope = 0x00000006u" in text[3], f"a camera's node: {text[3]}")
    check(".fovy = SR_FLOAT_TO_FIXED(60.0)" in c.cameras[0] and ".near = SR_FLOAT_TO_FIXED(0.0078125)" in c.cameras[0]
          and ".scope = 0x00000006u" in c.cameras[0], f"a camera, its near plane off 0: {c.cameras[0]}")
    check("SR_FLOAT_TO_FIXED(2.0), SR_FLOAT_TO_FIXED(1.00390625)" in c.lights[0] and "SR_3D_NODE_LIGHT_SPOT" in c.lights[0]
          and ".spot_angle = SR_FLOAT_TO_FIXED(30.0)" in c.lights[0], f"a spot light, its intensity in its colour: {c.lights[0]}")
    check("SR_3D_NODE_HIDDEN | SR_3D_NODE_UNPICKABLE" in text[5] and ".scope" not in text[5], f"scope 0: hidden and unpickable: {text[5]}")
    check(c.sheared == 1 and ".parent = 6" in text[7] and ".parent = 7" in text[8] and ".id" in text[8],
          f"a shear: two nodes, the child under the inner: {text[6:9]}")


def check_sprite_nodes():
    c = scene_converter()
    objs = sprite_objects(m3g.BLEND_ALPHA, alpha_factor=128, scale=(2.0, 3.0, 1.0))
    objs[1].update(picking=1, scope=0xffffffff, translation=(0.0, 1.0, 0.0), refs=[])
    objs[1]["transform"][7] = 1.0
    twin = dict(objs[1], transform=list(objs[1]["transform"]))
    hidden = dict(objs[1], appearance=0, user_id=5)
    c.objects = objs + [twin, hidden]
    m3g.LOCAL_TRANSFORMS.clear()
    for i in (1, 5, 6):
        c.add_node(i, c.objects, 0, [])
    text = c.nodes
    check("SR_3D_NODE_KIND_SPRITE" in text[1] and ".object = 0" in text[1] and ".position = { SR_FLOAT_TO_FIXED(0.0), SR_FLOAT_TO_FIXED(1.0)" in text[1],
          f"a sprite's node, placed: {text[1]}")
    check(".fade = 127" in text[1], f"its alpha factor its fade: {text[1]}")
    check(len(c.sprite_names) == 1 and "SR_FLOAT_TO_FIXED(1.0), SR_FLOAT_TO_FIXED(1.0)" in c.sprite_text[0],
          f"a scaled sprite's size left to its node: {c.sprite_text}")
    check(".scale = { SR_FLOAT_TO_FIXED(2.0), SR_FLOAT_TO_FIXED(3.0), SR_FLOAT_TO_FIXED(1.0) }" in text[1], f"its node's scale: {text[1]}")
    alphas = [v >> 24 for v in texels(c.texture_text[-1], "#if defined(SR_PIXEL_XRGB8888)")]
    check(alphas[:3] == [255, 0, 128], f"in a scene, the alpha factor stays out of the texels: {alphas}")
    check("SR_3D_NODE_KIND_SPRITE" in text[2] and ".object = 0" in text[2], f"the same sprite again: the same one: {text[2]}")
    check("SR_3D_NODE_KIND" not in text[3] and ".id" in text[3], f"a sprite M3G doesn't draw: a group, findable: {text[3]}")


def transformed(translation=(0.0, 0.0, 0.0), scale=(1.0, 1.0, 1.0), angle=0.0, axis=(0.0, 0.0, 1.0), **fields):
    """A Group placed by T R S."""
    m = m3g.multiply(m3g.rotation(angle, axis), [scale[0], 0, 0, 0, 0, scale[1], 0, 0, 0, 0, scale[2], 0, 0, 0, 0, 1.0])
    m[3], m[7], m[11] = translation
    return node(translation=translation, scale=scale, orientation=(angle, axis) if angle else None, transform=m, **fields)


def folded_nodes(fold, *objects):
    c = scene_converter()
    c.fold = fold
    c.objects = [None] + list(objects)
    c.add_node(1, c.objects, 0, [])
    return c


def check_folding():
    outer = transformed((1.0, 0.0, 0.0), (2.0, 2.0, 2.0), children=[2])
    inner = transformed((0.0, 1.0, 0.0), user_id=5, children=[3])
    leaf = transformed((0.0, 0.0, 1.0), user_id=9)
    c = folded_nodes(False, outer, inner, leaf)
    check(c.folded == 1 and len(c.nodes) == 3, f"an unnamed group folds, named ones stay: {c.nodes}")
    check("SR_FLOAT_TO_FIXED(1.0), SR_FLOAT_TO_FIXED(2.0), SR_FLOAT_TO_FIXED(0.0)" in c.nodes[1] and ".scale = { SR_FLOAT_TO_FIXED(2.0)" in c.nodes[1]
          and ".parent" not in c.nodes[1], f"its child placed by both: {c.nodes[1]}")
    c = folded_nodes(True, transformed((1.0, 0.0, 0.0), (2.0, 2.0, 2.0), children=[2]), transformed((0.0, 1.0, 0.0), user_id=5, children=[3]),
                     transformed((0.0, 0.0, 1.0), user_id=9))
    check(c.folded == 2 and len(c.nodes) == 2 and "SR_FLOAT_TO_FIXED(1.0), SR_FLOAT_TO_FIXED(2.0), SR_FLOAT_TO_FIXED(2.0)" in c.nodes[1],
          f"--fold: named groups fold too, an empty one stays: {c.nodes}")
    c = folded_nodes(True, transformed(scale=(1.0, 3.0, 1.0), children=[2]), transformed(angle=30.0, user_id=9))
    check(c.folded == 0, "a non-uniform scale above a rotated child stays")
    c = folded_nodes(True, transformed(children=[2], alpha_factor=128), transformed(user_id=9))
    check(c.folded == 0, "a faded group stays")


def check_name_clashes():
    c = scene_converter()
    first, second = c.unique_name(b"PickUp1"), c.unique_name(b"Pick-up1")
    check((first, second) == (b"PickUp1", b"Pick-up1"), "names whose defines differ stay as they are")
    again = c.unique_name(b"Pickup1")
    check(again == b"Pickup1_2" and c.node_names[again] == m3g.assets_hash(b"Pickup1_2"), f"a name whose define is another's: {again}")
    check(c.unique_name(b"PICKUP1") == b"PICKUP1_3", "and a third")
    check(c.unique_name(b"PickUp1") == b"PickUp1", "the same name twice is one name")


def check_background():
    c = converter()
    c.objects = [None, {"kind": m3g.IMAGE2D, "format": m3g.IMAGE_RGBA, "width": 2, "height": 1, "palette": b"",
                        "pixels": bytes((255, 0, 0, 255, 0, 0, 255, 0))}]
    background = {"color": (0, 255, 0, 255), "image": 1, "repeat_x": False, "repeat_y": False, "crop": (-1, 0, 4, 1),
                  "depth_clear": True, "color_clear": True}
    clear, color, name = c.background(background)
    xrgb = texels(c.texture_text[-1], "#if defined(SR_PIXEL_XRGB8888)")
    check(clear == "SR_3D_SCENE_CLEAR_COLOR" and color == (0, 255, 0), f"a background's clear and colour: {clear} {color}")
    check(xrgb == [0x00ff00, 0xff0000, 0x00ff00, 0x00ff00], f"a crop past the image: the colour outside, alpha over it: {[hex(v) for v in xrgb]}")
    clear, _, _ = c.background(dict(background, repeat_x=True, color_clear=False))
    check(clear == "SR_3D_SCENE_CLEAR_Z_BUFFER", "no colour clear: the z-buffer alone")
    c.background(dict(background, repeat_x=True, crop=(1, 0, 3, 1)))
    xrgb = texels(c.texture_text[-1], "#if defined(SR_PIXEL_XRGB8888)")
    check(xrgb == [0x00ff00, 0xff0000, 0x00ff00], f"a repeating crop: {[hex(v) for v in xrgb]}")
    check(c.background(None) == ("SR_3D_SCENE_CLEAR_COLOR", (0, 0, 0), None), "no Background: cleared black")


def check_scene_materials():
    c = converter()
    c.scene = True
    objs = objects(m3g.BLEND_ALPHA, diffuse_alpha=128)
    objs[1]["layer"] = 254
    objs[1]["fog"] = 3
    text, _ = material(c, objs)
    check(".layer = -2," in text, f"an appearance's layer on its material: {text}")
    check("fog dropped" not in c.notes, "a scene's fog isn't dropped by its materials")


def add_track(objects, prop, keys, duration=1000, repeat=m3g.REPEAT_LOOP, interpolation=m3g.INTERPOLATE_LINEAR, controller=None, user_id=0):
    """A track of a node's property, its sequence's keys (time, values), always active, on a
    controller of its own, or controller's index if given: its index."""
    objects.append({"kind": m3g.KEYFRAME_SEQUENCE, "keys": [(t, tuple(v)) for t, v in keys], "valid_first": 0, "valid_last": len(keys) - 1,
                    "duration": duration, "repeat": repeat, "interpolation": interpolation})
    if controller is None:
        objects.append({"kind": m3g.ANIMATION_CONTROLLER, "user_id": user_id, "speed": 1.0, "weight": 1.0, "active_start": 0, "active_end": 0,
                        "reference_sequence_time": 0.0, "reference_world_time": 0})
        controller = len(objects) - 1
    objects.append({"kind": m3g.ANIMATION_TRACK, "sequence": len(objects) - 1 - (controller == len(objects) - 1), "controller": controller, "property": prop})
    return len(objects) - 1


def channel_size(p):
    p = p.replace("SR_3D_NODE_CHANNEL_", "")
    return {"ROTATION": 4, "TRANSLATION": 3, "SCALE": 3, "EMISSIVE": 3, "DIFFUSE": 3, "SPECULAR": 3, "TEXCOORD_SCALE": 2, "TEXCOORD_OFFSET": 2,
            "LIGHT_COLOR": 3, "CAMERA_PLANES": 2}.get(p, 1)


def played(animation, clip, ms):
    """What an animation's channels hold at a time in milliseconds into one of its clips, as
    sr_3d_scene.h plays them: {(node, property): values}, or (node, property, submesh) of a material's."""
    _, channels, all_frames, clips, _ = animation
    first, frame_times, duration = clips[clip]
    count = (clips[clip + 1][0] if clip + 1 < len(clips) else len(all_frames)) - first
    frames = all_frames[first:first + count]
    if duration is not None:
        ms %= duration
    times = frame_times + ([duration] if duration is not None else [])
    k = max(i for i, t in enumerate(frame_times) if t <= ms + 1e-9)
    after = k + 1 if k + 1 < len(times) else k
    f = (ms - times[k]) / (times[after] - times[k]) if after != k else 0.0
    a, b = frames[k], frames[after % len(frames)]
    out, at = {}, 0
    for node, p, submesh in channels:
        p, _, flag = p.partition(" | ")
        n = channel_size(p)
        va, vb = a[at:at + n], (a if flag == "SR_3D_NODE_CHANNEL_STEPPED" else b)[at:at + n]
        if p[len("SR_3D_NODE_CHANNEL_"):] in ("EMISSIVE", "DIFFUSE", "SPECULAR", "SHININESS", "TRANSPARENCY", "TEXCOORD_SCALE", "TEXCOORD_OFFSET"):
            out[node, p, submesh] = [x + (y - x) * f for x, y in zip(va, vb)]
        elif p in ("SR_3D_NODE_CHANNEL_VISIBLE", "SR_3D_NODE_CHANNEL_PICKABLE"):
            out[node, p] = va
        elif p == "SR_3D_NODE_CHANNEL_ROTATION":
            if sum(x * y for x, y in zip(va, vb)) < 0:
                vb = [-c for c in vb]
            q = [x + (y - x) * f for x, y in zip(va, vb)]
            length = sum(c * c for c in q) ** 0.5
            out[node, p] = [c / length for c in q]
        else:
            out[node, p] = [x + (y - x) * f for x, y in zip(va, vb)]
        at += n
    return out


def expected_values(c, index, o3d, time, folded=None):
    """What M3G gives a node's channels at a time, as sr_3d_scene.h holds them: {(node, property): values}."""
    t, q, s, visible, alpha, pickable = c.folded_components(folded, *m3g.node_components(o3d, c.objects, time))
    return {(index, "SR_3D_NODE_CHANNEL_TRANSLATION"): [v * 4096 for v in t], (index, "SR_3D_NODE_CHANNEL_ROTATION"): list(q),
            (index, "SR_3D_NODE_CHANNEL_SCALE"): [v * 4096 for v in s], (index, "SR_3D_NODE_CHANNEL_VISIBLE"): [1 if visible else 0],
            (index, "SR_3D_NODE_CHANNEL_FADE"): [255 - alpha * 255], (index, "SR_3D_NODE_CHANNEL_PICKABLE"): [1 if pickable else 0]}


def worst_errors(c, animations, nodes):
    """The largest difference between what each animation's clips play and M3G's values, at every
    time each clip is sampled at, each clip alone: {(node, property): error}, a rotation's as
    1 - cos(half the angle off). nodes is (index, object, folded transform) for each animated node."""
    worst = {}
    for animation in animations:
        if not animation[1]:
            continue
        group = c.node_group(*next((o3d, c.objects) for index, o3d, _ in nodes if index == animation[1][0][0]))
        for k, (_, muted, times, _) in enumerate(c.clip_groups[group]):
            m3g.sample_clip(muted)
            for time in times:
                expected = {}
                for index, o3d, folded in nodes:
                    expected.update(expected_values(c, index, o3d, time, folded))
                for key, v in played(animation, k, time).items():
                    e = expected[key]
                    if key[1] == "SR_3D_NODE_CHANNEL_ROTATION":
                        error = 1.0 - abs(sum(x * y for x, y in zip(v, e)))
                    else:
                        error = max(abs(x - y) for x, y in zip(v, e))
                    worst[key] = max(worst.get(key, 0.0), error)
            m3g.sample_clip(())
    return worst


def check_channels():
    c = scene_converter()
    o = [None]
    mover = node(tracks=[add_track(o, m3g.PROPERTY_TRANSLATION, [(0, (0.0, 0.0, 0.0)), (500, (2.0, 0.0, 0.0))])])
    constant = node(tracks=[add_track(o, m3g.PROPERTY_SCALE, [(0, (2.0, 2.0, 2.0))])])
    # Its picking goes the other way, stored on but off as the clip starts.
    blink = node(tracks=[add_track(o, m3g.PROPERTY_VISIBILITY, [(0, (1.0,)), (300, (0.0,))], interpolation=m3g.INTERPOLATE_STEP),
                         add_track(o, m3g.PROPERTY_PICKABILITY, [(0, (0.0,)), (200, (1.0,))], interpolation=m3g.INTERPOLATE_STEP)])
    turner = node(tracks=[add_track(o, m3g.PROPERTY_ORIENTATION, [(0, (0.0, 0.0, 0.0, 1.0)), (1000, (0.0, 2 ** -0.5, 0.0, 2 ** -0.5))],
                                    repeat=0, interpolation=m3g.INTERPOLATE_SLERP)])
    shrinker = node(tracks=[add_track(o, m3g.PROPERTY_SCALE, [(0, (1.0,)), (500, (0.0,))]),
                            add_track(o, m3g.PROPERTY_ALPHA, [(0, (1.0,)), (500, (0.0,))])])
    child = node(tracks=[add_track(o, m3g.PROPERTY_TRANSLATION, [(0, (0.0, 0.0, 0.0)), (500, (2.0, 0.0, 0.0))])])
    outer = transformed((0.0, 0.0, 5.0), (2.0, 2.0, 2.0), children=[len(o) + 6])
    roots = list(range(len(o), len(o) + 6))
    c.objects = o + [mover, constant, blink, turner, shrinker, outer, child]
    m3g.LOCAL_TRANSFORMS.clear()
    c.file_clips()
    for i in roots:
        c.add_node(i, c.objects, 0, [])
    c.nodes.append("{ .parent = 1, .animation = @ANIMATION@, .kind = SR_3D_NODE_KIND_MESH },")
    c.nodes.append("{ .parent = 4, .animation = @ANIMATION@, .kind = SR_3D_NODE_KIND_MESH },")
    c.posed_skins = [(len(c.nodes) - 2, 1, c.node_group(mover, c.objects)), (len(c.nodes) - 1, None, c.node_group(turner, c.objects))]
    animations = c.node_animations()
    text = c.nodes
    check(len(c.clip_groups) == 6 and all(len(group) == 1 for group in c.clip_groups),
          f"controllers that share no node: a group and a clip each: {[len(g) for g in c.clip_groups]}")
    turning = c.clip_groups[c.node_group(turner, c.objects)][0]
    check(turning[0] == "clip0" and turning[3] is False and turning[2][-1] == 1000.0 and
          c.clip_groups[c.node_group(mover, c.objects)][0][2][-1] == 1000.0,
          f"each group's clip on a timeline of its own, unnamed clip0: {turning[0]} {turning[2][-1]} {turning[3]}")
    channels = {(n, p) for _, chans, _, _, _ in animations for n, p, _ in chans}
    check(channels == {(1, "SR_3D_NODE_CHANNEL_TRANSLATION"), (3, "SR_3D_NODE_CHANNEL_VISIBLE"), (3, "SR_3D_NODE_CHANNEL_PICKABLE"), (4, "SR_3D_NODE_CHANNEL_ROTATION"),
                       (5, "SR_3D_NODE_CHANNEL_SCALE"), (5, "SR_3D_NODE_CHANNEL_FADE"), (6, "SR_3D_NODE_CHANNEL_TRANSLATION")},
          f"channels for what changes alone: {sorted(channels)}")
    check(".scale = { SR_FLOAT_TO_FIXED(2.0)" in text[2], f"a track that doesn't change: its value placed, no channel: {text[2]}")
    check("SR_3D_NODE_HIDDEN" not in text[5] and "SR_3D_NODE_HIDDEN" not in text[3], f"a node scaled to nothing by its animation stays visible: {text[5]}")
    check(len(text) == 9 and ".parent" not in text[6] and ".position = { SR_FLOAT_TO_FIXED(0.0), SR_FLOAT_TO_FIXED(0.0), SR_FLOAT_TO_FIXED(5.0) }" in text[6]
          and ".scale = { SR_FLOAT_TO_FIXED(2.0)" in text[6], f"a group folded above a moving node: the node placed by both: {text[6]}")
    # Played as sr_3d_scene.h plays them, every channel comes within the tolerance of M3G's values.
    worst = worst_errors(c, animations, ((1, mover, None), (3, blink, None), (4, turner, None), (5, shrinker, None), (6, child, outer["transform"])))
    check(worst[1, "SR_3D_NODE_CHANNEL_TRANSLATION"] <= 4096 * 2 * m3g.TOLERANCE * 2, f"a translation played: {worst[1, 'SR_3D_NODE_CHANNEL_TRANSLATION'] / 4096}")
    check(worst[6, "SR_3D_NODE_CHANNEL_TRANSLATION"] <= 4096 * 4 * m3g.TOLERANCE * 2, f"under a folded group: {worst[6, 'SR_3D_NODE_CHANNEL_TRANSLATION'] / 4096}")
    check(worst[4, "SR_3D_NODE_CHANNEL_ROTATION"] < 1e-4, f"a rotation played, 1 - cos(half the angle off): {worst[4, 'SR_3D_NODE_CHANNEL_ROTATION']}")
    check(worst[3, "SR_3D_NODE_CHANNEL_VISIBLE"] == 0, "a visibility held exactly")
    check(worst[3, "SR_3D_NODE_CHANNEL_PICKABLE"] == 0 and "SR_3D_NODE_UNPICKABLE" in text[3], f"picking held exactly, and at rest as its clip starts: {text[3]}")
    scales = []
    for _, chans, frames, _, _ in animations:
        at = 0
        for n, p, _ in chans:
            size = channel_size(p)
            if p == "SR_3D_NODE_CHANNEL_SCALE":
                scales += [v for frame in frames for v in frame[at:at + size]]
            at += size
    check(scales and 0 not in scales, f"a scale to nothing: never 0 in a key frame: {sorted(set(scales))[:3]}")
    mover_animation = next(i for i, (_, chans, _, _, _) in enumerate(animations) if (1, "SR_3D_NODE_CHANNEL_TRANSLATION", 0) in chans)
    own = len(animations) - 1
    check(not animations[own][1] and animations[own][0] == len(text) - 1 and animations[own][4] == ["clip0"],
          f"a skin on a node without channels: an animation of its own, on its node, its clips named: {animations[own]}")
    check((f".animation = {mover_animation}" in text[-2]) == (mover_animation != 0) and "@" not in text[-2] and f".animation = {own}" in text[-1],
          f"each skin posed by its node's animation: {text[-2:]}")
    # No pick reaches a scope of 0, whatever its tracks say.
    unreached = node(scope=0, tracks=blink["tracks"])
    c.objects.append(unreached)
    made = len(c.channel_nodes)
    c.add_node(len(c.objects) - 1, c.objects, 0, [])
    check(len(c.channel_nodes) == made and "SR_3D_NODE_HIDDEN | SR_3D_NODE_UNPICKABLE" in c.nodes[-1], f"scope 0: neither shown nor picked by a track: {c.nodes[-1]}")
    check(worst[5, "SR_3D_NODE_CHANNEL_FADE"] <= 2.5, f"a fade played: {worst[5, 'SR_3D_NODE_CHANNEL_FADE']}")


def check_held():
    """Animated cameras and lights."""
    c = scene_converter()
    o = [None]
    glow = node(m3g.LIGHT, mode=m3g.LIGHT_OMNI, color=(255, 0, 51), intensity=9.0, attenuation=(1.0, 0.0, 0.0),
                tracks=[add_track(o, m3g.PROPERTY_INTENSITY, [(0, (1.0,)), (500, (3.0,))])])
    # Both change, so their product isn't a straight line. It moves too.
    shift = node(m3g.LIGHT, mode=m3g.LIGHT_DIRECTIONAL, color=(0, 0, 0), intensity=1.0,
                 tracks=[add_track(o, m3g.PROPERTY_COLOR, [(0, (0.0, 1.0, 0.0)), (1000, (1.0, 0.0, 2.0))], repeat=0)])
    controller = o[shift["tracks"][0]]["controller"]
    shift["tracks"] += [add_track(o, m3g.PROPERTY_INTENSITY, [(0, (0.0,)), (1000, (2.0,))], repeat=0, controller=controller),
                        add_track(o, m3g.PROPERTY_TRANSLATION, [(0, (0.0, 0.0, 0.0)), (1000, (2.0, 0.0, 0.0))], repeat=0, controller=controller)]
    zoom = node(m3g.CAMERA, projection=m3g.PROJECTION_PERSPECTIVE, fovy=60.0, near=1.0, far=100.0,
                tracks=[add_track(o, m3g.PROPERTY_FIELD_OF_VIEW, [(0, (60.0,)), (500, (20.0,))]),
                        add_track(o, m3g.PROPERTY_NEAR_DISTANCE, [(0, (0.0,)), (500, (2.0,))])])
    flat = node(m3g.CAMERA, projection=m3g.PROJECTION_PARALLEL, fovy=10.0, near=0.0, far=50.0,
                tracks=[add_track(o, m3g.PROPERTY_FIELD_OF_VIEW, [(0, (10.0,)), (500, (0.0,))])])
    generic = node(m3g.CAMERA, projection=m3g.PROJECTION_GENERIC, tracks=[add_track(o, m3g.PROPERTY_FIELD_OF_VIEW, [(0, (60.0,)), (500, (20.0,))])])
    steady = node(m3g.LIGHT, mode=m3g.LIGHT_AMBIENT, color=(255, 255, 255), intensity=1.0, tracks=[add_track(o, m3g.PROPERTY_INTENSITY, [(0, (0.5,))])])
    roots = list(range(len(o), len(o) + 6))
    c.objects = o + [glow, shift, zoom, flat, generic, steady]
    m3g.LOCAL_TRANSFORMS.clear()
    c.file_clips()
    for i in roots:
        c.add_node(i, c.objects, 0, [])
    animations = c.node_animations()
    channels = {(n, p[len("SR_3D_NODE_CHANNEL_"):]) for a in animations for n, p, _ in a[1]}
    check(channels == {(1, "LIGHT_COLOR"), (2, "LIGHT_COLOR"), (2, "TRANSLATION"), (3, "CAMERA_FOVY"), (3, "CAMERA_PLANES"), (4, "CAMERA_FOVY")},
          f"channels of cameras and lights, none of what stays or is dropped: {sorted(channels)}")

    def at(index, name, ms):
        return next(v for a in animations for key, v in played(a, 0, ms).items() if key == (index, "SR_3D_NODE_CHANNEL_" + name))

    def near(a, b, tolerance=1.0):
        return all(abs(x - y * 4096) <= tolerance for x, y in zip(a, b))

    check(near(at(1, "LIGHT_COLOR", 500.0), (3.0, 0.0, 0.6)) and near(at(1, "LIGHT_COLOR", 0.0), (1.0, 0.0, 0.2)), f"a light's intensity: its colour: {at(1, 'LIGHT_COLOR', 500.0)}")
    check(".color = { SR_FLOAT_TO_FIXED(1.0), SR_FLOAT_TO_FIXED(0.0)" in c.lights[0], f"a light at rest as its clip starts: {c.lights[0]}")
    worst = max(abs(v - e * 4096) for t in range(0, 1001, 10) for f in [t / 1000.0]
                for v, e in zip(at(2, "LIGHT_COLOR", float(t)), (f * 2 * f, (1 - f) * 2 * f, min(2 * f, 1.0) * 2 * f)))
    check(worst <= m3g.COLOR_TOLERANCE * 4096 * 2, f"a light's colour times its intensity, each channel of the colour at most 1: {worst / 4096}")
    check(near(at(3, "CAMERA_FOVY", 250.0), (40.0,), 200) and near(at(3, "CAMERA_PLANES", 500.0), (2.0, 100.0)) and near(at(3, "CAMERA_PLANES", 0.0), (1 / 128, 100.0)),
          f"a camera zooming, its near plane off 0 and its far one with it: {at(3, 'CAMERA_FOVY', 250.0)} {at(3, 'CAMERA_PLANES', 0.0)}")
    check(near(at(4, "CAMERA_FOVY", 500.0), (1 / 64,)), f"an orthographic camera's height, 1/64 at least: {at(4, 'CAMERA_FOVY', 500.0)}")
    check("SR_FLOAT_TO_FIXED(0.5)" in c.lights[2], f"a track that doesn't change: its value the light's: {c.lights[2]}")


def check_stepped():
    # A node that jumps as it turns: its translation held, its rotation blended through the jumps.
    # One whose translation blends, then jumps back as it loops, isn't stepped.
    c = scene_converter()
    o = [None]
    places = [(0, (0.0, 0.0, 0.0)), (400, (2.0, 0.0, 0.0)), (700, (0.0, 5.0, 0.0))]
    hopper = node(tracks=[add_track(o, m3g.PROPERTY_TRANSLATION, places, interpolation=m3g.INTERPOLATE_STEP)])
    hopper["tracks"].append(add_track(o, m3g.PROPERTY_ORIENTATION, [(0, (0.0, 0.0, 0.0, 1.0)), (1000, (0.0, 1.0, 0.0, 0.0))], controller=o[hopper["tracks"][0]]["controller"],
                                      interpolation=m3g.INTERPOLATE_SLERP))
    slider = node(tracks=[add_track(o, m3g.PROPERTY_TRANSLATION, [(0, (0.0, 0.0, 0.0)), (1000, (2.0, 0.0, 0.0))])])
    c.objects = o + [hopper, slider]
    m3g.LOCAL_TRANSFORMS.clear()
    c.file_clips()
    for i in (len(o), len(o) + 1):
        c.add_node(i, c.objects, 0, [])
    animations = c.node_animations()
    channels = {(n, p[len("SR_3D_NODE_CHANNEL_"):]) for a in animations for n, p, _ in a[1]}
    check(channels == {(1, "TRANSLATION | SR_3D_NODE_CHANNEL_STEPPED"), (1, "ROTATION"), (2, "TRANSLATION")}, f"what only jumps stepped, and nothing else: {sorted(channels)}")
    worst = worst_errors(c, animations, ((1, hopper, None), (2, slider, None)))
    check(worst[1, "SR_3D_NODE_CHANNEL_TRANSLATION"] == 0 and worst[1, "SR_3D_NODE_CHANNEL_ROTATION"] < 1e-4, f"a node that jumps as it turns: {worst}")
    # Two actions that each hold a node still, in places of their own: blended from one to the other.
    # Its scale jumps in the first alone, which is enough.
    c = scene_converter()
    o = [None]
    sitting = add_track(o, m3g.PROPERTY_TRANSLATION, [(0, (0.0, 0.0, 0.0)), (500, (0.0, 0.0, 0.0))])
    standing = add_track(o, m3g.PROPERTY_TRANSLATION, [(0, (0.0, 2.0, 0.0)), (500, (0.0, 2.0, 0.0))])
    poser = node(tracks=[sitting, standing,
                         add_track(o, m3g.PROPERTY_SCALE, [(0, (1.0, 1.0, 1.0)), (500, (2.0, 2.0, 2.0))], interpolation=m3g.INTERPOLATE_STEP, controller=o[sitting]["controller"]),
                         add_track(o, m3g.PROPERTY_SCALE, [(0, (1.0, 1.0, 1.0))], controller=o[standing]["controller"])])
    c.objects = o + [poser]
    m3g.LOCAL_TRANSFORMS.clear()
    c.file_clips()
    c.add_node(len(o), c.objects, 0, [])
    animations = c.node_animations()
    channels = {p[len("SR_3D_NODE_CHANNEL_"):] for a in animations for _, p, _ in a[1]}
    check(len(animations[0][3]) == 2 and channels == {"TRANSLATION", "SCALE | SR_3D_NODE_CHANNEL_STEPPED"}, f"a pose that changes from clip to clip alone isn't stepped: {channels}")


def check_clips():
    # A character whose controllers, "walk" and "run", each move its two legs and its arm: clips,
    # played on the character; and a fan spinning on a controller of its own beside it. Walking, the
    # arm shakes, which takes many more key frames than the legs have: an animation of its own.
    c = scene_converter()
    c.names = {7: b"walk", 8: b"run", 9: b"ant"}
    o = [None]
    walk = run = None
    legs = []
    for side in (1.0, -1.0, 0.0):
        shakes = [(50 * k, (side, float(k % 2), 0.0)) for k in range(11)]
        walking = add_track(o, m3g.PROPERTY_TRANSLATION, [(0, (side, 0.0, 0.0)), (500, (side, 1.0, 0.0))] if side else shakes, controller=walk, user_id=7)
        walk = o[walking]["controller"]
        running = add_track(o, m3g.PROPERTY_TRANSLATION, [(0, (side, 0.0, 0.0)), (250, (side, 0.0, 2.0))], duration=500, controller=run, user_id=8)
        run = o[running]["controller"]
        legs.append(node(tracks=[walking, running]))
    fan = node(tracks=[add_track(o, m3g.PROPERTY_ORIENTATION, [(0, (0.0, 0.0, 0.0, 1.0)), (2000, (0.0, 1.0, 0.0, 0.0))], duration=4000)])
    ant = node(user_id=9, children=[len(o) + 1, len(o) + 2, len(o) + 3])
    c.objects = o + [ant] + legs + [fan]
    m3g.LOCAL_TRANSFORMS.clear()
    c.file_clips()
    for i in (len(o), len(o) + 4):
        c.add_node(i, c.objects, 0, [])
    character = c.node_group(legs[0], c.objects)
    c.nodes.append("{ .parent = 1, .animation = @ANIMATION@, .kind = SR_3D_NODE_KIND_MESH },")
    c.node_info.append((1, m3g.identity(), None))
    c.posed_skins = [(len(c.nodes) - 1, None, character)]
    animations = c.node_animations()
    names = [[name for name, _, _, _ in group] for group in c.clip_groups]
    check(sorted(names) == [["clip0"], ["walk", "run"]], f"controllers that drive the same node: clips named by their userIDs; the rest one clip: {names}")
    check(c.clip_groups[character][1][2][-1] == 500.0 and c.clip_groups[character][0][1] == frozenset({id(c.objects[run])}),
          f"each clip on its own timeline, the other muted: {c.clip_groups[character][1][2][-1]}")
    mine = [a for a in animations if a[1] and a[1][0][0] in (2, 3, 4)]
    check([[n for n, _, _ in a[1]] for a in mine] == [[2, 3], [4]] and all(a[0] == 1 and len(a[3]) == 2 and a[4] == ["walk", "run"] for a in mine) and ".id" in c.nodes[1],
          f"a group of clips: split by key frames, all on the nodes' common ancestor, which has an id: {[(a[0], a[1], len(a[3]), a[4]) for a in mine]}")
    check(len(mine[0][2]) < len(mine[1][2]) / 2, f"the legs without the arm's key frames: {[len(a[2]) for a in mine]}")
    lengths = [[duration if duration is not None else times[-1] for _, times, duration in a[3]] for a in mine]
    check(all(length == lengths[0] for length in lengths), f"a group's animations' clips as long as each other: {lengths}")
    check(f".animation = {animations.index(mine[0])}" in c.nodes[-1] or animations.index(mine[0]) == 0 and "@" not in c.nodes[-1],
          f"a skin in a group of clips posed by the group's first animation: {c.nodes[-1]}")
    worst = worst_errors(c, animations, ((2, legs[0], None), (3, legs[1], None), (4, legs[2], None), (5, fan, None)))
    check(max(v for (n, p), v in worst.items() if p == "SR_3D_NODE_CHANNEL_TRANSLATION") <= 4096 * 2 * m3g.TOLERANCE * 2,
          f"each clip plays its controller alone: {worst}")
    walked = played(mine[0], 0, 500.0)[2, "SR_3D_NODE_CHANNEL_TRANSLATION"]
    ran = played(mine[0], 1, 250.0)[2, "SR_3D_NODE_CHANNEL_TRANSLATION"]
    check(abs(walked[1] - 4096) < 64 and abs(walked[2]) < 64 and abs(ran[2] - 2 * 4096) < 64 and abs(ran[1]) < 64,
          f"walk lifts the leg, run swings it, neither blended into the other: {walked} {ran}")
    m3g.sample_clip(())


def check_timeline():
    # Lengths and speeds that aren't whole steps of 1 / 4096 s, whose jumps are sampled just before
    # and after them, and whose loops end at the value they start from.
    for duration, speed in ((1000, 1.0), (667, 1.0), (6667, 1.0), (1001, 0.7), (333, 3.0)):
        for kind, keys, jumps in ((m3g.INTERPOLATE_LINEAR, [(0, (0.0,)), (duration, (1.0,))], (0,)),
                                  (m3g.INTERPOLATE_STEP, [(duration * k // 4, (k / 4,)) for k in range(4)], (0, 1, 2, 3))):
            o = [None]
            add_track(o, m3g.PROPERTY_ALPHA, keys, duration=duration, interpolation=kind)
            o[2]["speed"] = speed
            track = m3g.node_tracks({"tracks": [3]}, o)[0]
            times, loops = m3g.timeline([track], lambda message: None)
            values = [m3g.sequence_value(track["sequence"], m3g.track_weight(track, t)[1])[0] for t in times]
            check(loops and values[0] == 0.0 and abs(values[-1]) < 0.002 and abs(times[-1] - duration / speed) < 0.3, f"a loop over {duration / speed} ms ends as it starts: {values[-1]} at {times[-1]}")
            for k in jumps:
                at = (keys[k][0] or duration) / speed
                around = [(t, v) for t, v in zip(times, values) if abs(t - at) < 1.0]
                before, after = keys[k - 1][1][0], keys[k][1][0]
                check(any(abs(v - before) < 0.01 for _, v in around) and any(abs(v - after) < 0.002 for _, v in around), f"a jump at {at} ms: {around}")


def surface_scene(texture=None, material=None, coordinates=(0, 1), appearance=None):
    """A converter with an object list to add tracks to, and a function that ends it: the list holds
    a square of two submeshes, the second alone animated, drawn with the texture and material whose
    changes are given. coordinates are the texture's at two of its corners."""
    o = objects(m3g.BLEND_ALPHA, alphas=[255] * 4)
    o[2]["blending"] = m3g.BLEND_ALPHA
    o[4].update({"translation": (0.0, 0.0, 0.0), "scale": (1.0, 1.0, 1.0), "orientation": None, "matrix": None, "tracks": [], "wrap_s": m3g.WRAP_REPEAT, "wrap_t": m3g.WRAP_REPEAT})
    o[4].update(texture or {})
    if o[4]["transform"] == "made":
        o[4]["transform"] = m3g.multiply(m3g.rotation(*o[4]["orientation"]), m3g.trs_matrix((0.0, 0.0, 0.0), (0.0, 0.0, 0.0, 1.0), o[4]["scale"]))
    o[5].update({"width": 128, "height": 128, "pixels": bytes([255, 128, 0, 255]) * 128 * 128})
    o[3].update({"tracks": []})
    o[3].update(material or {})
    o[1].update(appearance or {})
    a, b = coordinates

    def array(components, values):
        o.append({"kind": m3g.VERTEX_ARRAY, "component_size": 2, "components": components, "vertices": len(values) // components, "values": values})
        return len(o) - 1

    positions = array(3, [0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0])
    normals = array(3, [0, 0, 32767] * 4)
    texcoords = array(2, [a, a, b, a, a, b, b, b])
    o.append({"kind": m3g.VERTEX_BUFFER, "default_color": (255, 255, 255, 255), "positions": positions, "position_bias": (0.0, 0.0, 0.0), "position_scale": 1.0,
              "normals": normals, "colors": 0, "texcoords": [(texcoords, (0.25, 0.25, 0.0), 0.5)]})
    o.append({"kind": m3g.TRIANGLE_STRIP_ARRAY, "indices": [0, 1, 2, 3], "lengths": [4]})
    still = [dict(o[k], tracks=[]) for k in (1, 3, 4)]
    o += still
    n = len(o)
    o[n - 3].update({"material": n - 2, "textures": [n - 1]})
    o[n - 1]["transform"] = m3g.identity()
    submeshes = [(n - 4, n - 3), (n - 4, 1)]

    def finish(c, *nodes):
        c.objects = o + list(nodes)
        c.last_bounds = c.last_skin_group = None
        m3g.LOCAL_TRANSFORMS.clear()
        c.file_clips()
        for i, root in enumerate(nodes):
            c.add_node(len(o) + i, c.objects, 0, [])
        return c.node_animations()

    return o, {"kind": m3g.MESH, "vertex_buffer": n - 5, "submeshes": submeshes}, finish


def drawn_texcoords(c, played_values, node_index):
    """The animated submesh's texture coordinates as sr_3d draws them: its mesh's, by its channels'
    scale and offset or else its material's."""
    text = c.mesh_text[0]
    uvs = [int(v) for v in re.search(r"_texcoords0\[\] PROGMEM = \{([^}]*)\}", text).group(1).replace(",", " ").split()]
    reach = float(re.search(r"\.texcoords0_scale = SR_FLOAT_TO_FIXED\(([-0-9.e]+)\)", text).group(1))
    strip = [int(v) for v in re.search(r"_strips1\[\] PROGMEM = \{([^}]*)\}", text).group(1).replace(",", " ").split()]
    name = re.findall(r"\.material = &(\w+),", text)[1]
    material_text = next(t for t in c.material_text if f" {name} = " in t)

    def pair(field, channel, otherwise):
        if (node_index, "SR_3D_NODE_CHANNEL_" + channel, 1) in played_values:
            return [v / 4096 for v in played_values[node_index, "SR_3D_NODE_CHANNEL_" + channel, 1]]
        found = re.search(field + r" = \{ SR_FLOAT_TO_FIXED\(([-0-9.e]+)\), SR_FLOAT_TO_FIXED\(([-0-9.e]+)\)", material_text)
        return [float(v) for v in found.groups()] if found else otherwise

    scale, offset = pair("texcoord_scale", "TEXCOORD_SCALE", [1.0, 1.0]), pair("texcoord_offset", "TEXCOORD_OFFSET", [0.0, 0.0])
    return [[uvs[2 * v + k] / 65535 * reach * scale[k] + offset[k] for k in range(2)] for v in dict.fromkeys(strip)]


def check_surfaces():
    # Each texture's coordinates as they are drawn, at every time that it is sampled at.
    half_turn = (0.0, 0.0, 1.0, 0.0)
    cases = (
        ("a scroll", {}, [(m3g.PROPERTY_TRANSLATION, [(0, (0.0, 0.0, 0.0)), (1000, (1.0, -2.0, 0.0))], m3g.INTERPOLATE_LINEAR)], (0, 1)),
        ("one whose coordinates start below 0", {}, [(m3g.PROPERTY_TRANSLATION, [(0, (0.0, 0.0, 0.0)), (1000, (1.0, 0.0, 0.0))], m3g.INTERPOLATE_LINEAR)], (-5, 3)),
        ("a flipbook", {}, [(m3g.PROPERTY_TRANSLATION, [(250 * k, (k / 4, 0.0, 0.0)) for k in range(4)], m3g.INTERPOLATE_STEP)], (0, 1)),
        ("a scale, about coordinates below 0", {}, [(m3g.PROPERTY_SCALE, [(0, (1.0, 1.0, 1.0)), (500, (3.0, 2.0, 1.0))], m3g.INTERPOLATE_LINEAR)], (-5, 3)),
        ("a scroll of one scaled and turned as stored", {"scale": (2.0, 0.5, 1.0), "orientation": (90.0, (0.0, 0.0, 1.0)), "transform": "made"},
         [(m3g.PROPERTY_TRANSLATION, [(0, (0.0, 0.0, 0.0)), (500, (0.5, 0.0, 0.0))], m3g.INTERPOLATE_LINEAR)], (0, 1)),
        ("a constant turn from its track", {}, [(m3g.PROPERTY_ORIENTATION, [(0, half_turn)], m3g.INTERPOLATE_LINEAR),
                                                (m3g.PROPERTY_TRANSLATION, [(0, (0.0, 0.0, 0.0)), (500, (0.5, 0.0, 0.0))], m3g.INTERPOLATE_LINEAR)], (0, 1)),
    )
    for what, stored, tracks, coordinates in cases:
        c = scene_converter()
        o, mesh, finish = surface_scene(stored, coordinates=coordinates)
        o[4]["tracks"] = [add_track(o, p, keys, interpolation=kind) for p, keys, kind in tracks]
        animations = finish(c, node(**mesh))
        check(len(animations) == 1 and animations[0][0] == 1 and {(n, s) for n, _, s in animations[0][1]} == {(1, 1)},
              f"{what}: channels of the submesh that has it alone, played on its node: {[(a[0], a[1]) for a in animations]}")
        values = o[4]
        worst = 0.0
        for time in c.clip_groups[c.surface_group[id(o[4])]][0][2][:-1]:
            sample = m3g.animated(values, o, time, None)
            turn = m3g.identity()
            if m3g.PROPERTY_ORIENTATION in sample:
                turn = m3g.quaternion_matrix(sample[m3g.PROPERTY_ORIENTATION])
            elif values["orientation"] is not None:
                turn = m3g.rotation(*values["orientation"])
            t, s = sample.get(m3g.PROPERTY_TRANSLATION, values["translation"]), sample.get(m3g.PROPERTY_SCALE, values["scale"])
            a, b = (0.5 * v + 0.25 for v in coordinates)
            drawn = drawn_texcoords(c, played(animations[0], 0, time), 1)
            for (x, y), got in zip(((a, a), (b, a), (a, b), (b, b)), drawn):
                want = m3g.transform_point(turn, (s[0] * x, s[1] * y, 0.0))
                worst = max(worst, max(abs(want[k] + t[k] - got[k]) for k in range(2)))
        check(worst < 0.6 / 128, f"{what}: its coordinates where M3G has them: off by {worst}")
    # Without a jump's own key frame, the scroll would slide back over its last sample.
    keys = [(0, (0.0, 0.0, 0.0)), (1000, (1.0, 0.0, 0.0))]
    c = scene_converter()
    o, mesh, finish = surface_scene()
    o[4]["tracks"] = [add_track(o, m3g.PROPERTY_TRANSLATION, keys)]
    animations = finish(c, node(**mesh))
    _, times, duration = animations[0][3][0]
    check(len(times) == 2 and duration == 1000.0 and 999.0 <= times[1] < 1000.0, f"a scroll that loops: two key frames, the last just before it does: {times} {duration}")

    # Lengths that aren't whole steps of 1 / 4096 s: the scroll still ends at its start's value, and
    # a flipbook's pictures change within a step or two.
    for duration, speed in ((667, 1.0), (6667, 1.0), (1001, 0.7), (333, 3.0)):
        c = scene_converter()
        o, mesh, finish = surface_scene()
        steps = [(duration * k // 4, (k / 4, 0.0, 0.0)) for k in range(4)]
        o[4]["tracks"] = [add_track(o, m3g.PROPERTY_TRANSLATION, [(0, (0.0, 0.0, 0.0)), (duration, (1.0, 0.0, 0.0))], duration=duration)]
        other = {**mesh, "submeshes": mesh["submeshes"][:1]}
        o[next(i for i in reversed(range(len(o))) if o[i]["kind"] == m3g.TEXTURE2D)]["tracks"] = [
            add_track(o, m3g.PROPERTY_TRANSLATION, steps, duration=duration, interpolation=m3g.INTERPOLATE_STEP)]
        for controller in o[1:]:
            if controller["kind"] == m3g.ANIMATION_CONTROLLER:
                controller["speed"] = speed
        animations = finish(c, node(**mesh), node(**other))
        scroll = next(a for a in animations if a[1][0][2] == 1)
        pages = next(a for a in animations if a[1][0][2] == 0)
        lasts = duration / speed
        middle = played(scroll, 0, lasts / 2)[1, "SR_3D_NODE_CHANNEL_TEXCOORD_OFFSET", 1][0]
        check(len(scroll[2]) == 2 and abs(middle - 2048) <= 8, f"a scroll over {lasts} ms: {len(scroll[2])} key frames, half way at {middle}")
        for t, (x, _, _) in steps:
            got = played(pages, 0, t / speed + 0.5)[1, "SR_3D_NODE_CHANNEL_TEXCOORD_OFFSET", 0][0]
            check(got == x * 4096, f"a flipbook over {lasts} ms, just after {t / speed}: {got}")
        stepped = [{p.endswith(" | SR_3D_NODE_CHANNEL_STEPPED") for _, p, _ in a[1]} for a in (pages, scroll)]
        check(len(pages[2]) == 4 and stepped == [{True}, {False}], f"a flipbook: stepped, a key frame a picture, unlike a scroll: {len(pages[2])} {stepped}")

    # One that turns keeps its transform as stored.
    c = scene_converter()
    o, mesh, finish = surface_scene()
    o[4]["tracks"] = [add_track(o, m3g.PROPERTY_ORIENTATION, [(0, (0.0, 0.0, 0.0, 1.0)), (500, half_turn)])]
    animations = finish(c, node(**mesh))
    check(not animations and any("textures that turn" in n for n in c.notes), f"a texture that turns: no channels, and said: {animations} {c.notes}")

    # Materials.
    def of_material(prop, keys, untextured=False, **changes):
        c = scene_converter()
        o, mesh, finish = surface_scene(material=changes, appearance={"textures": []} if untextured else None)
        o[3]["tracks"] = [add_track(o, prop, keys)]
        animations = finish(c, node(**mesh))
        return c, {p: played(animations[0], 0, 500.0)[n, p, s] for n, p, s in animations[0][1]} if animations else {}

    fade = [(0, (1.0,)), (500, (0.25,))]
    c, values = of_material(m3g.PROPERTY_ALPHA, fade)
    check(list(values) == ["SR_3D_NODE_CHANNEL_TRANSPARENCY"] and abs(values["SR_3D_NODE_CHANNEL_TRANSPARENCY"][0] - 0.75 * 4096) <= 1, f"a material's alpha: its transparency: {values}")
    c, values = of_material(m3g.PROPERTY_ALPHA, fade, tracking=1)
    check(values == {}, f"a material whose colours are the vertices': its alpha isn't drawn: {values}")
    red = [(0, (0.0, 0.0, 0.0)), (500, (1.0, 0.0, 2.0))]
    c, values = of_material(m3g.PROPERTY_DIFFUSE_COLOR, red, untextured=True)
    check(values == {"SR_3D_NODE_CHANNEL_DIFFUSE": [4096, 0, 4096]}, f"a diffuse colour, each channel at most 1: {values}")
    c, values = of_material(m3g.PROPERTY_DIFFUSE_COLOR, red)
    check(values == {} and any("diffuse colour dropped" in n for n in c.notes), f"a textured material's diffuse colour: dropped, and said: {values} {c.notes}")
    c, values = of_material(m3g.PROPERTY_EMISSIVE_COLOR, [(0, (0.0, 0.0, 0.0)), (500, (0.5, 0.5, 0.5))], diffuse=(255, 51, 255, 255))
    got = values.get("SR_3D_NODE_CHANNEL_EMISSIVE", [0, 0, 0])
    check(abs(got[0] - 2048) <= 1 and abs(got[1] - 5 * 2048) <= 1, f"a textured material's emissive colour, over the mesh colour that it is multiplied by: {values}")
    c, values = of_material(m3g.PROPERTY_SHININESS, [(0, (10.0,)), (500, (300.0,))])
    check(values == {"SR_3D_NODE_CHANNEL_SHININESS": [128 * 4096]}, f"a shininess, at most 128: {values}")

    # A controller that drives a node too, as content has one drive a whole scene.
    for period, together in ((1000, True), (300, False)):
        c = scene_converter()
        o, mesh, finish = surface_scene()
        moving = add_track(o, m3g.PROPERTY_TRANSLATION, [(0, (0.0, 0.0, 0.0)), (500, (2.0, 0.0, 0.0))])
        o[4]["tracks"] = [add_track(o, m3g.PROPERTY_TRANSLATION, [(0, (0.0, 0.0, 0.0)), (period, (1.0, 0.0, 0.0))], duration=period, controller=o[moving]["controller"])]
        animations = finish(c, node(tracks=[moving], **mesh), node(tracks=[moving], **mesh))
        lasts = c.clip_groups[c.surface_group[id(o[4])]][0][2][-1]
        check(len(c.clip_groups) == (1 if together else 2) and abs(lasts - period) < 0.3 and c.clip_groups[0][0][2][-1] == 1000.0,
              f"a texture's own length kept, and its nodes': {len(c.clip_groups)} groups, {lasts}")
        played_on = {}
        for a in animations:
            played_on.setdefault(a[0], set()).add(a[3][0][2])
        check(all(len(lengths) == 1 for lengths in played_on.values()), f"clips of different lengths on different nodes: {played_on}")
        textured = {(n, s) for a in animations for n, p, s in a[1] if p == "SR_3D_NODE_CHANNEL_TEXCOORD_OFFSET"}
        check(textured == {(1, 1), (2, 1)}, f"every node whose mesh has the texture: {textured}")

    # With no node free, one is added.
    c = scene_converter()
    o, mesh, finish = surface_scene()
    o[4]["tracks"] = [add_track(o, m3g.PROPERTY_TRANSLATION, keys, duration=2000)]
    o[3]["tracks"] = [add_track(o, m3g.PROPERTY_ALPHA, fade, duration=700)]
    moving = add_track(o, m3g.PROPERTY_TRANSLATION, [(0, (0.0, 0.0, 0.0)), (500, (2.0, 0.0, 0.0))])
    animations = finish(c, node(tracks=[moving], **mesh))
    check(sorted(a[0] for a in animations) == [0, 1, 2] and len(c.nodes) == 3 == len(c.node_info) and ".parent = 1" in c.nodes[2],
          f"three clips, their nodes the mesh's, the prefab's and one added: {[a[0] for a in animations]} {c.nodes}")

    # A character's actions: its texture switches with them.
    c = scene_converter()
    o, mesh, finish = surface_scene()
    walking = add_track(o, m3g.PROPERTY_TRANSLATION, [(0, (0.0, 0.0, 0.0)), (500, (1.0, 0.0, 0.0))])
    running = add_track(o, m3g.PROPERTY_TRANSLATION, [(0, (0.0, 0.0, 0.0)), (250, (0.0, 2.0, 0.0))], duration=500)
    o[4]["tracks"] = [add_track(o, m3g.PROPERTY_TRANSLATION, [(0, (0.25, 0.0, 0.0)), (100, (0.5, 0.0, 0.0))], interpolation=m3g.INTERPOLATE_STEP, controller=o[walking]["controller"]),
                      add_track(o, m3g.PROPERTY_TRANSLATION, [(0, (0.0, 0.75, 0.0))], controller=o[running]["controller"])]
    animations = finish(c, node(tracks=[walking, running], **mesh))
    offsets = [next(v for a in animations for key, v in played(a, clip, 300.0).items() if key[1:] == ("SR_3D_NODE_CHANNEL_TEXCOORD_OFFSET", 1)) for clip in (0, 1)]
    check(len(c.clip_groups) == 1 and {a[0] for a in animations} == {1} and offsets == [[2048, 0], [0, 3072]],
          f"a character's texture in its actions' clips: {len(c.clip_groups)} groups, {offsets}")


if __name__ == "__main__":
    sys.stdout.reconfigure(line_buffering=True)
    check_kinds()
    check_materials()
    check_lighting()
    check_texels()
    check_sprites()
    check_placements()
    check_names()
    check_nodes()
    check_sprite_nodes()
    check_name_clashes()
    check_folding()
    check_background()
    check_scene_materials()
    check_channels()
    check_held()
    check_stepped()
    check_clips()
    check_timeline()
    check_surfaces()
    print(f"check_m3g: {len(failures)} failed" if failures else "check_m3g: ok")
    sys.exit(1 if failures else 0)
