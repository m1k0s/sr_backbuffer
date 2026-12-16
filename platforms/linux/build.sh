#!/bin/sh
# Builds a Linux app:
#   platforms/linux/build.sh [debug|release] [app] [compiler flags...]
# (release by default) makes platforms/linux/build/<configuration>/<app>. The app is a folder in
# apps/, the test app (demo, whose executable is backbuffer) by default; it builds from its
# own .c and .cpp files and those its sources.txt names, and its resources/ folder, if it has
# one, is copied to <app>_resources beside it. Flags after them (defines, say:
# -DTEST_NUKLEAR=1 -DSR_PIXEL_XRGB8888) are added to CFLAGS, which can also be set in the
# environment; anything else is an error. Needs a C and C++ compiler and the
# X11 headers (libx11-dev, libxext-dev for MIT-SHM); with libxrender-dev the frame is scaled on
# the X server (LINUX_XRENDER), without it (or with LINUX_XRENDER=0 in the environment) on
# the CPU; with libxi-dev a trackpad's pinch is a zoom (LINUX_XINPUT). Every build compiles every source, so a build with other flags replaces the last.
# Quiet but for errors, except on a CI runner (CI set, as Actions does), where it prints each
# command as it runs it.
set -e

# Runs a command, printed first on a CI runner, as set -x would.
run()
{
    [ -z "$CI" ] || echo "+ $*"
    "$@"
}

usage="usage: $0 [debug|release] [app] [compiler flags, e.g. -DTEST_NUKLEAR=1 ...]"
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
configuration=${1:-release}
case $configuration in
    debug) optimise="-O0 -g -DDEBUG=1" ;;
    release) optimise="-O3 -DNDEBUG=1" ;;
    *) echo "$usage" >&2; exit 1 ;;
esac
[ $# -gt 0 ] && shift
app=demo
case $1 in
    -*|'') ;;
    *) app=$1; shift ;;
esac
[ -d "$repo/apps/$app" ] || { echo "$0: no app in apps/$app" >&2; echo "$usage" >&2; exit 1; }
executable=$app
[ "$app" = demo ] && executable=backbuffer
for flag in "$@"; do
    case $flag in
        -*) CFLAGS="$CFLAGS $flag" ;;
        *) echo "$0: not a compiler flag: $flag" >&2; echo "$usage" >&2; exit 1 ;;
    esac
done
out=$here/build/$configuration
objects=$out/obj/$app
run mkdir -p "$objects"
run rm -f "$objects"/*.o

cc=${CC:-cc}
cxx=${CXX:-c++}
# -ldl for dlopen (libdbus, platform_keep_screen_on) where glibc is older than 2.34.
libs="-lX11 -lXext -lpthread -lm -ldl"
# RENDER where its header is installed, unless LINUX_XRENDER=0 (to time the CPU's scaling).
render=0
if [ "${LINUX_XRENDER:-1}" != 0 ] && [ -f /usr/include/X11/extensions/Xrender.h ]; then
    render=1
    libs="$libs -lXrender"
fi
# XInput2, for a trackpad's pinch (2.4's gestures), where its header is installed.
xinput=0
if [ -f /usr/include/X11/extensions/XInput2.h ]; then
    xinput=1
    libs="$libs -lXi"
fi

# The pixel format the backbuffer is in, unless CFLAGS picks one: 565, as on the boards.
case " $CFLAGS " in
    *SR_PIXEL_*) pixel= ;;
    *) pixel=-DSR_PIXEL_RGB565 ;;
esac

shared=$(sed -e '/^#/d' -e '/^$/d' -e "s|^-I|-I$repo/|" "$repo/platforms/desktop/build_flags.txt")
common="$optimise $pixel -DLINUX_XRENDER=$render -DLINUX_XINPUT=$xinput -Wall -Wextra -Werror -I$repo/apps/$app $shared -I$here/src $CFLAGS"
# On one line, as each compile is a line of the job list below.
common=$(echo $common)

sources="$repo/platforms/posix/platform_posix.c $here/src/main_linux.c"
for source in "$repo/platforms/desktop"/*.c "$repo/apps/$app"/*.c "$repo/apps/$app"/*.cpp; do
    [ -f "$source" ] && sources="$sources $source"
done
if [ -f "$repo/apps/$app/sources.txt" ]; then
    sources="$sources $(sed -e '/^#/d' -e '/^$/d' -e "s|^|$repo/|" "$repo/apps/$app/sources.txt" | tr '\n' ' ')"
fi

# Every source at once, a job per core; then link.
jobs=$(nproc 2>/dev/null || echo 4)
{
    for source in $sources; do
        case $source in
            *.cpp) echo "$cxx -std=c++14 -c $common -o $objects/$(basename "$source" .cpp).o $source" ;;
            *) echo "$cc -std=gnu99 -c $common -o $objects/$(basename "$source" .c).o $source" ;;
        esac
    done
} | tr '\n' '\0' | xargs -0 -P "$jobs" -I{} sh ${CI:+-x} -c '{}'
run $cxx -o "$out/$executable" "$objects"/*.o $libs
# The app's resources (PLATFORM_FILES_RESOURCES) beside it, named by it: every app is built here.
run rm -rf "$out/${executable}_resources"
if [ -d "$repo/apps/$app/resources" ]; then
    run cp -R "$repo/apps/$app/resources" "$out/${executable}_resources"
fi
echo "built $out/$executable (RENDER: $([ $render = 1 ] && echo yes || echo no, install libxrender-dev), pinch: $([ $xinput = 1 ] && echo yes || echo no, install libxi-dev))"
