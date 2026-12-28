# Fails the build if ESP-IDF's start-up code doesn't call the function in main_esp32.cpp that sets
# the data cache's size (DATA_CACHE_KB). Without the --wrap flag, or with a framework that sets the
# cache another way, the program links without a warning and runs with the framework's smaller
# cache, while the heap still goes without the larger one's RAM. The linker leaves out a function
# that nothing calls, so the program's symbols say.

import subprocess

Import("env")

FUNCTION = "__wrap_rom_config_data_cache_mode"


def check(target, source, env):
    nm = env.subst("$CC").replace("gcc", "nm")
    symbols = subprocess.run([nm, str(target[0])], env=env["ENV"], stdout=subprocess.PIPE, text=True, check=True).stdout
    if FUNCTION in symbols.split():
        return 0
    print("data_cache.py: nothing calls %s, so the data cache isn't DATA_CACHE_KB (main_esp32.cpp)" % FUNCTION)
    return 1


env.AddPostAction("$BUILD_DIR/${PROGNAME}.elf", check)
