#!/bin/sh
# Compiles the build program, tools/build/build.c, into tools/build/bin/build if it isn't
# there; once there, it rebuilds itself when build.c changes. The flags are build.c's
# SELF_COMPILER and SELF_FLAGS: change both together. The new program is renamed into place,
# so builds started together don't see half of one.
set -e
here=$(cd "$(dirname "$0")" && pwd)
[ -x "$here/bin/build" ] && exit 0
mkdir -p "$here/bin"
cc -std=c99 -O2 -Wall -Wextra -Werror -o "$here/bin/build.$$" "$here/build.c"
mv -f "$here/bin/build.$$" "$here/bin/build"
