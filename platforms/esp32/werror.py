# Makes the warnings the Arduino framework downgrades errors again in our own code.
#
# The framework's flags (framework-arduinoespressif32-libs/<chip>/flags/c_flags and
# cpp_flags) include -Wno-error= for these warnings, so -Werror lets them through. A later
# -Werror=X wins over an earlier -Wno-error=X, but build_flags come before the framework's
# flags, so they are appended here, after them, to the sources inside the project only: the
# framework's own sources keep their flags (USBMSC.cpp warns maybe-uninitialized).
# unused-function stays off: [common] passes -Wno-unused-function.

import os

Import("env")

FLAGS = [
    "-Werror=maybe-uninitialized",
    "-Werror=uninitialized",
    "-Werror=unused-variable",
    "-Werror=unused-but-set-variable",
    "-Werror=array-bounds",
    "-Werror=deprecated-declarations",
    "-Werror=extra",
]

project_dir = os.path.join(env.subst("$PROJECT_DIR"), "")


def werror(build_env, node):
    if not node.srcnode().get_abspath().startswith(project_dir):
        return node
    return build_env.Object(node, CCFLAGS=build_env["CCFLAGS"] + FLAGS)


env.AddBuildMiddleware(werror)
