# With -DDATA_CACHE_KB=32 or 64 in the build flags, has ESP-IDF's start-up code call the function in
# main_esp32.cpp that sets the data cache's size, by the linker's --wrap, and fails the build if it
# doesn't. Without DATA_CACHE_KB, or with 0, it does nothing: the cache is the framework's size.
#
# The check is for a framework that sets the cache another way: the program would link without a
# warning and run with the framework's cache, while the heap went without the larger one's RAM. The
# linker leaves out a function that nothing calls, so the program's symbols say.

import re
import subprocess

Import("env")

FUNCTION = "rom_config_data_cache_mode"


def check(target, source, env):
    nm = env.subst("$CC").replace("gcc", "nm")
    symbols = subprocess.run([nm, str(target[0])], env=env["ENV"], stdout=subprocess.PIPE, text=True, check=True).stdout
    if "__wrap_" + FUNCTION in symbols.split():
        return 0
    print("data_cache.py: nothing calls __wrap_%s, so the data cache isn't DATA_CACHE_KB (main_esp32.cpp)" % FUNCTION)
    return 1


# After flags.py, which drops the env's value for one in PLATFORMIO_BUILD_FLAGS.
size = re.search(r"-D\s*DATA_CACHE_KB=(\d+)", " ".join(env.get("BUILD_FLAGS", [])))
if size and int(size.group(1)) != 0:
    env.Append(BUILD_FLAGS=["-Wl,--wrap=" + FUNCTION])
    env.AddPostAction("$BUILD_DIR/${PROGNAME}.elf", check)
