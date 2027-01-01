# Packs a PlatformIO project's folders of files into what its uploads write, for
# sr_esp32_resources_open() to open (sr_esp32.h). library.json names this script, so PlatformIO runs it
# in every project that has the library. It does nothing unless the project's platformio.ini has the
# option, which takes a pack a line, as a partition's label and a folder in the project:
#
#   board_build.partitions = partitions.csv
#   custom_sr_backbuffer_resources = resources my_files
#
# It is sr_backbuffer_create_resources_image() (project_include.cmake) for PlatformIO, and the pack is
# the same. It runs once the framework has found the partition table, and before the platform reads the
# list of images to upload.

import os
import sys

from SCons.Script import DefaultEnvironment

Import("env")

# The library's own environment is env: the upload is the project's.
project = DefaultEnvironment()
option = env.GetProjectOption("custom_sr_backbuffer_resources", "")
lines = [line.split(None, 1) for line in option.splitlines() if line.strip()]
# A project can have an env for a computer too, which has no partitions.
if lines and "PARTITIONS_TABLE_CSV" in project:
    # PlatformIO runs a library's script in the script's folder.
    sys.path.insert(0, os.getcwd())
    # No __pycache__ in the project's copy of the library.
    sys.dont_write_bytecode = True
    import resources_image

    root = project.subst("$PROJECT_DIR")
    packs = []
    for line in lines:
        folder = os.path.join(root, line[1].strip()) if len(line) == 2 else None
        if folder is None or not os.path.isdir(folder):
            sys.exit("custom_sr_backbuffer_resources: \"%s\" isn't a partition's label and a folder in %s" % (" ".join(line), root))
        packs.append((line[0], folder))
    resources_image.add(project, os.path.join(root, project.subst("$PARTITIONS_TABLE_CSV")), packs)
