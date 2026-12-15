#!/usr/bin/env python3
"""Turns the frames regression.sh --compare dumped into images to look at.

    python3 compare.py OUT CONFIGURATION...
    python3 compare.py --png PPM...


For each configuration, reads the PPM frames the check driver wrote to OUT/<configuration>/old
and OUT/<configuration>/new (the same names in each), and writes OUT/<configuration>/<name>.png:
before, after, and the difference, the pixels that changed in red over a dimmed copy of the
after. A frame that changed also gets OUT/<configuration>/<name>-zoom.png, the three panels
cropped to the box around its changed pixels and enlarged, and a line on stdout giving how many
pixels changed, where, and the zoom's path. A frame in new alone, one only the working tree
draws, is shown alone. Then writes OUT/index.html, the images by configuration, setting and
scene. With --png, writes each PPM as a PNG beside it, for regression.sh --show. Python's
standard library alone.
"""
import html
import os
import struct
import sys
import zlib

GAP = 8  # pixels between the panels
ZOOM_PAD = 8  # pixels around the changed ones in a zoom
ZOOM_SIZE = 320  # a zoom's enlarged box reaches about this many pixels on its longer side
ZOOM_MAX = 16  # the most a zoom enlarges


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
    """The before, after and difference panels of two frames of the same size, in one image,
    then how many pixels changed and the box around them, (left, top, right, bottom) inclusive,
    or None when none did."""
    width, height, before = old
    _, _, after = new
    total = width * 3 + GAP * 2
    rows = []
    gap = b"\x40\x40\x40" * GAP
    changed, left, top, right, bottom = 0, width, height, -1, -1
    for y in range(height):
        a = before[y * width * 3:(y + 1) * width * 3]
        b = after[y * width * 3:(y + 1) * width * 3]
        if a == b:
            diff = bytes(value // 3 for value in b)
        else:
            diff = bytearray(width * 3)
            for x in range(0, width * 3, 3):
                if a[x:x + 3] != b[x:x + 3]:
                    diff[x:x + 3] = b"\xff\x00\x00"
                    changed += 1
                    left, right = min(left, x // 3), max(right, x // 3)
                    top, bottom = min(top, y), max(bottom, y)
                else:
                    diff[x] = b[x] // 3
                    diff[x + 1] = b[x + 1] // 3
                    diff[x + 2] = b[x + 2] // 3
        rows.append(a + gap + b + gap + bytes(diff))
    box = (left, top, right, bottom) if changed else None
    return (total, height, b"".join(rows)), changed, box


def zoom(panels, width, height, box):
    """The box of the side-by-side panels' frames, padded by ZOOM_PAD, in each of the three
    panels, enlarged by a whole factor so that its longer side reaches about ZOOM_SIZE."""
    total, _, rgb = panels
    left, top = max(box[0] - ZOOM_PAD, 0), max(box[1] - ZOOM_PAD, 0)
    right, bottom = min(box[2] + ZOOM_PAD, width - 1), min(box[3] + ZOOM_PAD, height - 1)
    crop_width, crop_height = right - left + 1, bottom - top + 1
    factor = max(1, min(ZOOM_MAX, ZOOM_SIZE // max(crop_width, crop_height)))
    gap = b"\x40\x40\x40" * GAP
    rows = []
    for y in range(top, bottom + 1):
        row = []
        for panel in range(3):
            start = (y * total + panel * (width + GAP) + left) * 3
            pixels = rgb[start:start + crop_width * 3]
            row.append(b"".join(pixels[x:x + 3] * factor for x in range(0, len(pixels), 3)))
        line = gap.join(row)
        rows.extend([line] * factor)
    return crop_width * factor * 3 + GAP * 2, len(rows), b"".join(rows)


def main():
    if sys.argv[1] == "--png":
        for path in sys.argv[2:]:
            write_png(os.path.splitext(path)[0] + ".png", *read_ppm(path))
            os.remove(path)
        return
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
        changes = {}  # by setting and scene: (frame, pixels changed, box, zoom's path)
        for name in names:
            new = read_ppm(os.path.join(new_folder, name))
            old_path = os.path.join(old_folder, name)
            old = read_ppm(old_path) if os.path.exists(old_path) else None
            stem = name[:-len(".ppm")]
            setting_scene, index = stem.rsplit("-", 1)
            box = None
            if old is None:
                write_png(os.path.join(folder, stem + "-new.png"), *new)
            elif old[:2] == new[:2]:
                panels, changed, box = side_by_side(old, new)
                write_png(os.path.join(folder, stem + ".png"), *panels)
                if box:
                    zoom_path = os.path.join(folder, stem + "-zoom.png")
                    write_png(zoom_path, *zoom(panels, new[0], new[1], box))
                    changes.setdefault(setting_scene, []).append((index, changed, box, zoom_path))
            else:  # resized between the versions: before and after only
                write_png(os.path.join(folder, stem + "-old.png"), *old)
                write_png(os.path.join(folder, stem + "-new.png"), *new)
            if setting_scene != heading:
                heading = setting_scene
                page.append("<h3>%s</h3>" % html.escape(setting_scene.replace("-", " ", 1)))
            if old is None:
                page.append('<p>frame %s (new: the old revision doesn\'t draw it)</p><img src="%s/%s-new.png">'
                            % (index, html.escape(configuration), html.escape(stem)))
            elif box:
                page.append('<p>frame %s: %d pixels changed in %dx%d at (%d,%d)</p><img src="%s/%s-zoom.png"><br><img src="%s/%s.png">'
                            % (index, changed, box[2] - box[0] + 1, box[3] - box[1] + 1, box[0], box[1],
                               html.escape(configuration), html.escape(stem), html.escape(configuration), html.escape(stem)))
            elif old[:2] == new[:2]:
                page.append('<p>frame %s</p><img src="%s/%s.png">' % (index, html.escape(configuration), html.escape(stem)))
            else:
                page.append('<p>frame %s (its size changed)</p><img src="%s/%s-old.png"> <img src="%s/%s-new.png">'
                            % (index, html.escape(configuration), html.escape(stem), html.escape(configuration), html.escape(stem)))
        # One line a setting and scene: each frame's changed pixels, the box around them all,
        # and the zoom of the frame that changed most.
        for setting_scene, frames in changes.items():
            left = min(f[2][0] for f in frames)
            top = min(f[2][1] for f in frames)
            right = max(f[2][2] for f in frames)
            bottom = max(f[2][3] for f in frames)
            most = max(frames, key=lambda f: f[1])
            print("  %s %s: %s pixels changed in frames %s, within %dx%d at (%d,%d); most in %s"
                  % (configuration, setting_scene.replace("-", " ", 1), ", ".join(str(f[1]) for f in frames),
                     ", ".join(f[0] for f in frames), right - left + 1, bottom - top + 1, left, top,
                     os.path.relpath(most[3])))
    with open(os.path.join(out, "index.html"), "w") as f:
        f.write("\n".join(page) + "\n")


if __name__ == "__main__":
    # Each line as it comes, into a pipe or a file too, for whoever follows the output.
    sys.stdout.reconfigure(line_buffering=True)
    main()
