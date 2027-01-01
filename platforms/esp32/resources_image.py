# Packs folders and adds them to what PlatformIO's upload writes, each at its partition's offset: a
# module for resources.py (our apps) and package_resources.py (the PlatformIO package).

import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "tools"))
import pack_resources


def read_partitions(env, table):
    """The partitions of a CSV table, as the framework's own tool reads it: it works out the offsets
    left blank, and sizes such as 1M."""
    for framework, folder in (("framework-arduinoespressif32", "tools"),
                              ("framework-espidf", os.path.join("components", "partition_table"))):
        package = env.PioPlatform().get_package_dir(framework)
        if package and os.path.isfile(os.path.join(package, folder, "gen_esp32part.py")):
            sys.path.insert(0, os.path.join(package, folder))
            break
    import gen_esp32part

    gen_esp32part.quiet = True
    # Where the table itself goes, after which the first blank offset is. The framework has listed it by
    # the time a library's script runs.
    images = {os.path.basename(str(image[1])): str(image[0]) for image in env.get("FLASH_EXTRA_IMAGES", [])}
    gen_esp32part.offset_part_table = int(images.get("partitions.bin", "0x8000"), 0)
    try:
        with open(table, encoding="utf-8") as f:
            return gen_esp32part.PartitionTable.from_csv(f.read())
    except (OSError, gen_esp32part.InputError) as error:
        sys.exit("resources_image.py: %s: %s" % (table, error))


# esptool's --skip-flashed compares each image with an MD5 that the board computes of its flash, so
# whatever wrote the flash last, an unchanged pack (or bootloader) costs that check and no erase. It is
# an option of write-flash, after it, where upload_flags (put before the command) can't go; the
# platform sets UPLOADERFLAGS after these scripts run, so it goes in as the upload starts. An older
# esptool, whose command is write_flash, hasn't got it.
def skip_flashed(target, source, env):
    flags = list(env.get("UPLOADERFLAGS", []))  # none where the upload isn't esptool's
    if "write-flash" in flags and "--skip-flashed" not in flags:
        flags.insert(flags.index("write-flash") + 1, "--skip-flashed")
        env.Replace(UPLOADERFLAGS=flags)


def add(env, table, packs):
    """Packs each folder of packs, (partition label, folder), into the build folder, for the upload of
    env, the project's environment. table is the partition table's CSV."""
    partitions = read_partitions(env, table)
    for label, folder in packs:
        partition = partitions.find_by_name(label)
        if partition is None:
            sys.exit("resources_image.py: no partition %s in %s" % (label, table))
        image = os.path.join(env.subst("$BUILD_DIR"), label + ".pack")
        pack_resources.write(folder, image, partition.size)
        env.Append(FLASH_EXTRA_IMAGES=[("0x%x" % partition.offset, image)])
        # The platform makes firmware.factory.bin, all the images in one, only when it makes firmware.bin.
        env.Depends(os.path.join("$BUILD_DIR", "${PROGNAME}.bin"), image)
    env.AddPreAction("upload", skip_flashed)
