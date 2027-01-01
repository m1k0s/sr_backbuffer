# The QEMU env's upload: writes the images that a board's would into .pio/qemu_flash.bin, the flash of
# the ESP32-S3 that tools/board.py QEMU starts. The rest of it stays as it was, so an app's files (the
# files partition) last from one run to the next, as on a board. It isn't in the build folder, which
# PlatformIO empties when the flags change.

import os

Import("env")


def upload(target, source, env):
    path = os.path.join(env.subst("$PROJECT_WORKSPACE_DIR"), "qemu_flash.bin")
    size = int(env.BoardConfig().get("upload.flash_size").replace("MB", "")) << 20
    if not os.path.isfile(path) or os.path.getsize(path) != size:
        with open(path, "wb") as flash:
            flash.write(b"\xff" * size)
    images = list(env.get("FLASH_EXTRA_IMAGES", [])) + [("$ESP32_APP_OFFSET", str(source[0]))]
    with open(path, "r+b") as flash:
        for offset, image in images:
            with open(env.subst(str(image)), "rb") as file:
                flash.seek(int(env.subst(str(offset)), 0))
                flash.write(file.read())


env.Replace(UPLOADCMD=upload)
