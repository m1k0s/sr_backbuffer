#!/bin/sh
# Builds a macOS app with xcodebuild:
#   platforms/macos/build.sh [debug|release] [app] [compiler flags...]
# (release by default) into platforms/macos/build/<configuration>/<app>.app, e.g.
# build.sh debug -DTEST_NUKLEAR=1. The app is a folder in apps/ with a target of its name, the
# test app (demo, whose target is backbuffer) by default. The flags go into OTHER_CFLAGS, after
# the project's; one naming a pixel format (SR_PIXEL_*) replaces the project's SR_PIXEL_RGB565.
# XCODEBUILD_SETTINGS adds xcodebuild settings, e.g. CODE_SIGNING_ALLOWED=NO where the team's
# certificate isn't. Quiet but for errors, except on a CI runner (CI set, as Actions does), where
# it prints each command xcodebuild runs. Compiles through ccache where that is on PATH
# (SR_CCACHE=0 turns it off), as the other platforms' builds do.
set -e
usage="usage: $0 [debug|release] [app] [compiler flags, e.g. -DTEST_NUKLEAR=1 ...]"
here=$(cd "$(dirname "$0")" && pwd)
configuration=${1:-release}
case $configuration in
    debug) xcode_configuration=Debug ;;
    release) xcode_configuration=Release ;;
    *) echo "$usage" >&2; exit 1 ;;
esac
[ $# -gt 0 ] && shift
target=backbuffer
case $1 in
    -*|''|demo) ;;
    *) target=$1 ;;
esac
case $1 in
    -*|'') ;;
    *) shift ;;
esac
flags=
for flag in "$@"; do
    case $flag in
        -*) flags="$flags $flag" ;;
        *) echo "$0: not a compiler flag: $flag" >&2; echo "$usage" >&2; exit 1 ;;
    esac
done
case " $flags " in
    *SR_PIXEL_*) pixel=SR_PIXEL= ;;
    *) pixel= ;;
esac
# ccache can cache Xcode's compiles only without what changes on every build or that it can't
# follow: explicit modules, the build session file (whose time it would hash) and the index store.
# The Objective-C file's implicit modules need depend mode (Xcode passes -MMD) and the modules
# sloppiness, under which a change to the SDK's headers alone, without a new clang, isn't seen.
# CCACHE_BASEDIR makes the paths in the build folder relative, for hits from another checkout.
ccache=
if [ "$SR_CCACHE" != 0 ] && command -v ccache >/dev/null; then
    SR_CLANG=$(xcrun -f clang)
    CCACHE_BASEDIR=${CCACHE_BASEDIR:-$(cd "$here/../.." && pwd)}
    CCACHE_DEPEND=1
    CCACHE_SLOPPINESS=${CCACHE_SLOPPINESS:+$CCACHE_SLOPPINESS,}modules
    export SR_CLANG CCACHE_BASEDIR CCACHE_DEPEND CCACHE_SLOPPINESS
    ccache="CC=$here/ccache_clang.sh CLANG_ENABLE_EXPLICIT_MODULES=NO CLANG_MODULES_BUILD_SESSION_FILE= COMPILER_INDEX_STORE_ENABLE=NO"
fi
quiet=-quiet
[ -z "$CI" ] || { quiet=; set -x; }
cd "$here"
xcodebuild -target "$target" -configuration $xcode_configuration $quiet \
    CONFIGURATION_BUILD_DIR="$here/build/$configuration" OTHER_CFLAGS="\$(inherited)$flags" $pixel $ccache $XCODEBUILD_SETTINGS
echo "built $here/build/$configuration/$target.app"
