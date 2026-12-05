#!/usr/bin/env python3
"""Turns the frames regression.sh --compare dumped into images to look at.

    python3 compare.py OUT CONFIGURATION...

For each configuration, reads the PPM frames the check driver wrote to OUT/<configuration>/old
and OUT/<configuration>/new (the same names in each), and writes OUT/<configuration>/<name>.png:
before, after, and the difference, the pixels that changed in red over a dimmed copy of the
after. A frame in new alone, one only the working tree draws, is shown alone. Then writes
OUT/index.html, the images by configuration, setting and scene. Python's standard library alone.
"""
import html
import os
import struct
import sys
import zlib

GAP = 8  # pixels between the panels


def read_ppm(path):
    """Returns (width, height, RGB bytes) of a binary PPM as the check driver writes it."""
    with open(path, "rb") as f:
        data = f.read()
    fields, position = [], 0
    while len(fields) < 4:
        while data[position:position + 1].isspace():
            position += 1
        start = position
        while not data[position:position + 1].isspace():
            position += 1
        fields.append(data[start:position])
    if fields[0] != b"P6" or fields[3] != b"255":
        raise ValueError("%s: not an 8-bit binary PPM" % path)
    width, height = int(fields[1]), int(fields[2])
    return width, height, data[position + 1:position + 1 + width * height * 3]


def write_png(path, width, height, rgb):
    """Writes 8-bit RGB pixels, row by row from the top, as a PNG."""
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    stride = width * 3
    raw = b"".join(b"\x00" + rgb[y * stride:(y + 1) * stride] for y in range(height))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def side_by_side(old, new):
    """The before, after and difference panels of two frames of the same size, in one image."""
    width, height, before = old
    _, _, after = new
    total = width * 3 + GAP * 2
    rows = []
    gap = b"\x40\x40\x40" * GAP
    for y in range(height):
        a = before[y * width * 3:(y + 1) * width * 3]
        b = after[y * width * 3:(y + 1) * width * 3]
        diff = bytearray(width * 3)
        for x in range(0, width * 3, 3):
            if a[x:x + 3] != b[x:x + 3]:
                diff[x:x + 3] = b"\xff\x00\x00"
            else:
                diff[x] = b[x] // 3
                diff[x + 1] = b[x + 1] // 3
                diff[x + 2] = b[x + 2] // 3
        rows.append(a + gap + b + gap + bytes(diff))
    return total, height, b"".join(rows)


def main():
    out, configurations = sys.argv[1], sys.argv[2:]
    page = ["<!doctype html><meta charset=utf-8><title>regression: what changed</title>",
            "<style>body{font:14px sans-serif;background:#222;color:#ddd}img{image-rendering:pixelated;max-width:100%}"
            "h3{margin:18px 0 4px}p{margin:2px 0 10px;color:#999}</style>",
            "<h1>Frames that changed or are new</h1><p>Each image: before, after, and the pixels that changed in red.</p>"]
    for configuration in configurations:
        folder = os.path.join(out, configuration)
        old_folder, new_folder = os.path.join(folder, "old"), os.path.join(folder, "new")
        if not os.path.isdir(new_folder):
            continue
        names = sorted(os.listdir(new_folder), key=lambda n: (n.rsplit("-", 1)[0], int(n.rsplit("-", 1)[1].split(".")[0])))
        page.append("<h2>%s</h2>" % html.escape(configuration))
        heading = None
        for name in names:
            new = read_ppm(os.path.join(new_folder, name))
            old_path = os.path.join(old_folder, name)
            old = read_ppm(old_path) if os.path.exists(old_path) else None
            stem = name[:-len(".ppm")]
            if old is None:
                write_png(os.path.join(folder, stem + "-new.png"), *new)
            elif old[:2] == new[:2]:
                write_png(os.path.join(folder, stem + ".png"), *side_by_side(old, new))
            else:  # resized between the versions: before and after only
                write_png(os.path.join(folder, stem + "-old.png"), *old)
                write_png(os.path.join(folder, stem + "-new.png"), *new)
            setting_scene, index = stem.rsplit("-", 1)
            if setting_scene != heading:
                heading = setting_scene
                page.append("<h3>%s</h3>" % html.escape(setting_scene.replace("-", " ", 1)))
            if old is None:
                page.append('<p>frame %s (new: the old revision doesn\'t draw it)</p><img src="%s/%s-new.png">'
                            % (index, html.escape(configuration), html.escape(stem)))
            elif old[:2] == new[:2]:
                page.append('<p>frame %s</p><img src="%s/%s.png">' % (index, html.escape(configuration), html.escape(stem)))
            else:
                page.append('<p>frame %s (its size changed)</p><img src="%s/%s-old.png"> <img src="%s/%s-new.png">'
                            % (index, html.escape(configuration), html.escape(stem), html.escape(configuration), html.escape(stem)))
    with open(os.path.join(out, "index.html"), "w") as f:
        f.write("\n".join(page) + "\n")


if __name__ == "__main__":
    main()
