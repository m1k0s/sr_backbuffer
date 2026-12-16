# Compiles C and C++ through ccache when it is on PATH (SR_CCACHE=0 turns it off): a pre-script,
# as the platform builds its framework and libraries in envs cloned from this one before any
# post-script runs. It wraps the commands, not CC and CXX, which the platform sets afterwards.

import os
import shutil

Import("env")

ccache = shutil.which("ccache")
if ccache and os.environ.get("SR_CCACHE", "1") != "0":
    for name in ("CCCOM", "CXXCOM"):
        env[name] = '"%s" %s' % (ccache, env[name])
