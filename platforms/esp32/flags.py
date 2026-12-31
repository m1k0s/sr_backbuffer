# Lets the flags in PLATFORMIO_BUILD_FLAGS (tools/board.py --flags) override the env's own: a
# macro they define or undefine is dropped from the env's build_flags first, so -DNAME=VALUE
# replaces the env's NAME and -UNAME removes it. Without this, -D of a macro the env defines
# fails as a redefinition, and -U can't help, as PlatformIO puts it before every -D.
#
#   PLATFORMIO_BUILD_FLAGS="-DDATA_CACHE_KB=32" pio run -e T-Display-S3-AMOLED-touch

import os
import re

Import("env")

extra = os.environ.get("PLATFORMIO_BUILD_FLAGS", "").strip()
names = set(re.findall(r"(?:^|\s)-[DU]\s*([A-Za-z_]\w*)", extra))
if names:
    alternatives = "|".join(sorted(names))
    theirs = re.compile(r"(?:^|(?<=\s))-[DU]\s*(?:%s)(?:=\S*)?(?=\s|$)" % alternatives)
    flags = []
    for item in env.get("BUILD_FLAGS", []):
        # PlatformIO appends the variable's flags as an item of their own, after the env's.
        if item.strip() == extra:
            item = re.sub(r"(?:^|(?<=\s))-U\s*\w+(?=\s|$)", "", item)
        else:
            item = theirs.sub("", item)
        if item.strip():
            flags.append(item)
    env.Replace(BUILD_FLAGS=flags)
