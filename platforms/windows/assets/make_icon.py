#!/usr/bin/env python3
"""Makes backbuffer.ico, the Windows app's icon, from the macOS app's icon images.

    python3 platforms/windows/assets/make_icon.py

Run it again when the Mac icon (platforms/macos/Assets.xcassets/AppIcon.appiconset)
changes. Each size goes into the .ico as the PNG it is (Windows Vista and later read
PNG entries), so nothing is resized: Windows scales the nearest for sizes it lacks.
"""
import os
import struct

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = os.path.join(HERE, "..", "..", "macos", "Assets.xcassets", "AppIcon.appiconset")
SIZES = (16, 32, 64, 128, 256)  # an .ico entry is at most 256 pixels across


def main():
    images = []
    for size in SIZES:
        with open(os.path.join(SOURCE, "%d.png" % size), "rb") as f:
            images.append((size, f.read()))
    # ICONDIR, then an ICONDIRENTRY per image (a width or height of 0 means 256), then the images.
    data = struct.pack("<HHH", 0, 1, len(images))
    offset = 6 + 16 * len(images)
    for size, png in images:
        side = 0 if size == 256 else size
        data += struct.pack("<BBBBHHII", side, side, 0, 0, 1, 32, len(png), offset)
        offset += len(png)
    for _, png in images:
        data += png
    with open(os.path.join(HERE, "backbuffer.ico"), "wb") as f:
        f.write(data)


if __name__ == "__main__":
    main()
