#!/bin/sh
# Compiles the build program, tools/build/build.c, into tools/build/bin/build-<system>-<machine>
# (uname's -s and -m) if it isn't there, and prints its path; once there, it rebuilds itself
# when build.c changes. Each host has its own, so a tree copied or shared between a Mac and
# Linux keeps both. The flags are build.c's SELF_COMPILER and SELF_FLAGS: change both together.
# The new program is renamed into place, so builds started together don't see half of one.
set -e
here=$(cd "$(dirname "$0")" && pwd)
program="$here/bin/build-$(uname -s)-$(uname -m)"
if [ ! -x "$program" ]; then
    mkdir -p "$here/bin"
    cc -std=c99 -O2 -Wall -Wextra -Werror -o "$program.$$" "$here/build.c" >&2
    mv -f "$program.$$" "$program"
fi
echo "$program"
