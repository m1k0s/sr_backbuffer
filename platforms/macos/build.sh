#!/bin/sh
# Builds a macOS app with xcodebuild:
#   platforms/macos/build.sh [debug|release] [app] [compiler flags...]
# (release by default) into platforms/macos/build/<configuration>/<app>.app, e.g.
# build.sh debug -DTEST_NUKLEAR=1. The app is a folder in apps/ with a target of its name, the
# test app (demo, whose target is backbuffer) by default. The flags go into OTHER_CFLAGS, after
# the project's; one naming a pixel format (SR_PIXEL_*) replaces the project's SR_PIXEL_RGB565.
# XCODEBUILD_SETTINGS adds xcodebuild settings, e.g. CODE_SIGNING_ALLOWED=NO where the team's
# certificate isn't. Quiet but for errors, except on a CI runner (CI set, as Actions does), where
# it prints each command xcodebuild runs.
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
quiet=-quiet
[ -z "$CI" ] || { quiet=; set -x; }
cd "$here"
xcodebuild -target "$target" -configuration $xcode_configuration $quiet \
    CONFIGURATION_BUILD_DIR="$here/build/$configuration" OTHER_CFLAGS="\$(inherited)$flags" $pixel $XCODEBUILD_SETTINGS
echo "built $here/build/$configuration/$target.app"
