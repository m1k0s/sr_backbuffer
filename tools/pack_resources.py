#!/usr/bin/env python3
"""Packs a folder, such as an app's resources/, into one file, which a board maps from a flash
partition and reads in place (platforms/esp32/lib/sr_esp32/sr_esp32_resources.c):

    tools/pack_resources.py apps/hello_platform/resources resources.pack [--max BYTES]

Every file under the folder, by its path from it with / between folders, but hidden ones (a
name starting with ".", such as .DS_Store), and manifest.txt, which lists them all, one a line in
the same order, as the desktops' build writes it (tools/build/build.c's write_manifest): an app
can't list a folder (platform.h). Little-endian, offsets from the pack's start:

    header      magic "SRPK", version, file count, the pack's size: 4 bytes each
    entries     per file, sorted by name's UTF-8 bytes (for a binary search): its name's
                offset, its bytes' offset, its size and 0 (reserved): 4 bytes each
    names       each UTF-8 with a 0 after it
    files       each starting at a multiple of ALIGN, so that a struct is read in place

The version changes with the layout. The pack's file is written only when its bytes change.

A project that uses the library doesn't run this by hand: sr_backbuffer_create_resources_image()
(project_include.cmake) does in an ESP-IDF one, and platforms/esp32/package_resources.py in a
PlatformIO one.
"""

import argparse
import os
import struct
import sys

MAGIC = b"SRPK"
VERSION = 1
# Where every file starts: a multiple of this many bytes.
ALIGN = 16


def padded(length):
    return (length + ALIGN - 1) // ALIGN * ALIGN


def files(folder):
    """The folder's files as (name, path), sorted by name's UTF-8 bytes; none without it."""
    found = []
    if os.path.isdir(folder):
        for root, folders, names in os.walk(folder):
            folders[:] = [f for f in folders if not f.startswith(".")]
            for name in names:
                if name.startswith("."):
                    continue
                path = os.path.join(root, name)
                relative = os.path.relpath(path, folder).replace(os.sep, "/")
                found.append((relative, path))
    return sorted(found, key=lambda item: item[0].encode("utf-8"))


MANIFEST = "manifest.txt"


def pack(folder):
    """The pack of a folder's files and their manifest, as bytes."""
    listed = files(folder)
    if any(name == MANIFEST for name, _ in listed):
        sys.exit("pack_resources.py: %s/%s has the name of the list that a pack has of its files: rename it" % (folder, MANIFEST))
    manifest = "".join(name + "\n" for name, _ in listed).encode("utf-8")
    listed = sorted(listed + [(MANIFEST, None)], key=lambda item: item[0].encode("utf-8"))
    names = b""
    name_offsets = []
    start = 16 + 16 * len(listed)
    for name, _ in listed:
        name_offsets.append(start + len(names))
        names += name.encode("utf-8") + b"\0"
    data = bytearray(padded(start + len(names)))
    data[start:start + len(names)] = names
    entries = b""
    for (name, path), name_offset in zip(listed, name_offsets):
        if path is None:
            content = manifest
        else:
            with open(path, "rb") as f:
                content = f.read()
        offset = len(data)
        data += content
        data += bytes(padded(len(data)) - len(data))
        entries += struct.pack("<IIII", name_offset, offset, len(content), 0)
    data[0:16] = struct.pack("<4sIII", MAGIC, VERSION, len(listed), len(data))
    data[16:start] = entries
    return bytes(data)


def write(folder, out, most=None):
    """Packs folder into out, unless out holds the same bytes: its size, or exits if over most."""
    data = pack(folder)
    if most is not None and len(data) > most:
        sys.exit("pack_resources.py: %s packs to %u bytes, more than the %u the partition holds"
                 % (folder, len(data), most))
    if os.path.isfile(out):
        with open(out, "rb") as f:
            if f.read() == data:
                return len(data)
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, "wb") as f:
        f.write(data)
    return len(data)


if __name__ == "__main__":
    # Each line as it comes, into a pipe or a file too, for whoever follows the output.
    sys.stdout.reconfigure(line_buffering=True)
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("folder", help="the resources folder (missing: an empty pack)")
    parser.add_argument("out", help="the pack's file")
    parser.add_argument("--max", type=lambda text: int(text, 0), metavar="BYTES",
                        help="fail if the pack is bigger than this (0x for hexadecimal, as ESP-IDF gives a partition's size)")
    args = parser.parse_args()
    size = write(args.folder, args.out, args.max)
    print("%s: %u bytes" % (args.out, size))
