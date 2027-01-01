# Packs the app's resources/ (SR_APP, as app.py picks it) into the build folder's resources.bin
# with tools/pack_resources.py, and adds it to the images every upload writes when changed, at
# the resources partition's offset in the board's partition table (board_build.partitions). An
# app without resources/ gets an empty pack, so that one left by another app isn't read as its
# own.

import csv
import os
import sys

Import("env")

project = env.subst("$PROJECT_DIR")
sys.path.insert(0, os.path.join(project, "tools"))
sys.dont_write_bytecode = True
import pack_resources

app = os.environ.get("SR_APP", "demo")
table = os.path.join(project, env.BoardConfig().get("build.partitions"))
partition = None
with open(table) as f:
    for row in csv.reader(line for line in f if not line.lstrip().startswith("#")):
        row = [field.strip() for field in row]
        if row and row[0] == "resources":
            partition = (row[3], int(row[4], 0))
if partition is None:
    print("resources.py: no resources partition in %s" % table)
    env.Exit(1)

out = os.path.join(env.subst("$BUILD_DIR"), "resources.bin")
pack_resources.write(os.path.join(project, "apps", app, "resources"), out, partition[1])
env.Append(FLASH_EXTRA_IMAGES=[(partition[0], out)])


# Every upload lists the pack, but writes only the images not already on the board: esptool's
# --skip-flashed compares each one with an MD5 the board computes of its flash, so whatever
# wrote the flash last, an unchanged pack (or bootloader) costs that check and no erase. It is
# an option of write-flash, after it, where upload_flags (put before the command) can't go; the
# platform sets UPLOADERFLAGS after this script runs, so it goes in as the upload starts.
def skip_flashed(target, source, env):
    flags = list(env.get("UPLOADERFLAGS", []))  # none in the QEMU env, whose upload isn't esptool's
    if "write-flash" in flags and "--skip-flashed" not in flags:
        flags.insert(flags.index("write-flash") + 1, "--skip-flashed")
        env.Replace(UPLOADERFLAGS=flags)


env.AddPreAction("upload", skip_flashed)
