# Packs the app's resources/ (SR_APP, as app.py picks it) into the build folder's resources.pack
# with tools/pack_resources.py, and adds it to the images every upload writes when changed, at
# the resources partition's offset in the board's partition table (board_build.partitions). An
# app without resources/ gets an empty pack, so that one left by another app isn't read as its
# own.

import os
import sys

Import("env")

project = env.subst("$PROJECT_DIR")
sys.path.insert(0, os.path.join(project, "platforms", "esp32"))
sys.dont_write_bytecode = True
import resources_image

app = os.environ.get("SR_APP", "demo")
resources_image.add(env, os.path.join(project, env.BoardConfig().get("build.partitions")),
                    [("resources", os.path.join(project, "apps", app, "resources"))])
