#!/bin/sh
# Builds the Linux app: platforms/linux/build.sh [debug|release] (release by default) makes
# platforms/linux/build/<configuration>/backbuffer. Needs a C and C++ compiler and the X11
# headers (libx11-dev, libxext-dev for MIT-SHM); with libxrender-dev the frame is scaled on
# the X server (LINUX_XRENDER), without it (or with LINUX_XRENDER=0 in the environment) on
# the CPU. Extra flags (defines, say) can be passed in CFLAGS, e.g.
# CFLAGS="-DSR_PIXEL_888 -DTEST_NUKLEAR=1".
set -e

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
configuration=${1:-release}
case $configuration in
    debug) optimise="-O0 -g -DDEBUG=1" ;;
    release) optimise="-O3 -DNDEBUG=1" ;;
    *) echo "usage: $0 [debug|release]" >&2; exit 1 ;;
esac
out=$here/build/$configuration
mkdir -p "$out"

cc=${CC:-cc}
cxx=${CXX:-c++}
libs="-lX11 -lXext -lpthread -lm"
# RENDER where its header is installed, unless LINUX_XRENDER=0 (to time the CPU's scaling).
render=0
if [ "${LINUX_XRENDER:-1}" != 0 ] && [ -f /usr/include/X11/extensions/Xrender.h ]; then
    render=1
    libs="$libs -lXrender"
fi

# The pixel format the backbuffer is in, unless CFLAGS picks one: 565, as on the boards.
case " $CFLAGS " in
    *SR_PIXEL_*) pixel= ;;
    *) pixel=-DSR_PIXEL_565 ;;
esac

common="$optimise $pixel -DLINUX_XRENDER=$render -Wall -Wextra -Werror -Wno-missing-field-initializers
    -Wno-implicit-fallthrough -Wno-unused-function -Wno-unused-parameter -I$repo/src -I$repo/lib/backbuffer -I$repo/lib/nuklear
    -I$repo/external/Nuklear-4.13.4 -I$here/src $CFLAGS"
# On one line, as each compile is a line of the job list below.
common=$(echo $common)

sources="$repo/src/*.c $repo/lib/nuklear/nuklear_backbuffer.c $repo/external/Nuklear-4.13.4/demo/demo.c
    $repo/platforms/posix/platform_posix.c $here/src/main_linux.c"

# Every source at once, a job per core; then link.
jobs=$(nproc 2>/dev/null || echo 4)
{
    for source in $sources; do
        echo "$cc -std=gnu99 -c $common -o $out/$(basename "$source" .c).o $source"
    done
    echo "$cxx -std=c++14 -c $common -o $out/app.o $repo/src/app.cpp"
} | tr '\n' '\0' | xargs -0 -P "$jobs" -I{} sh -c '{}'
$cxx -o "$out/backbuffer" "$out"/*.o $libs
echo "built $out/backbuffer (RENDER: $([ $render = 1 ] && echo yes || echo no, install libxrender-dev))"
