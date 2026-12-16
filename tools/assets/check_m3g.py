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
    c.ambient = (0.2, 0.2, 0.2)
    c.textures, c.texture_text, c.materials, c.material_text = {}, [], {}, []
    c.crops, c.sheets, c.sheet_text = {}, {}, []
    c.top = m3g.identity()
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


if __name__ == "__main__":
    sys.stdout.reconfigure(line_buffering=True)
    check_kinds()
    check_materials()
    check_texels()
    check_sprites()
    print(f"check_m3g: {len(failures)} failed" if failures else "check_m3g: ok")
    sys.exit(1 if failures else 0)
