#!/bin/sh
# Builds the macOS app with xcodebuild:
#   platforms/macos/build.sh [debug|release] [compiler flags...]
# (release by default) into platforms/macos/build/<configuration>/backbuffer.app, e.g.
# build.sh debug -DTEST_NUKLEAR=1. The flags go into OTHER_CFLAGS, after the project's; one
# naming a pixel format (SR_PIXEL_*) replaces the project's SR_PIXEL_565. XCODEBUILD_SETTINGS
# adds xcodebuild settings, e.g. CODE_SIGNING_ALLOWED=NO where the team's certificate isn't.
set -e
usage="usage: $0 [debug|release] [compiler flags, e.g. -DTEST_NUKLEAR=1 ...]"
here=$(cd "$(dirname "$0")" && pwd)
configuration=${1:-release}
case $configuration in
    debug) xcode_configuration=Debug ;;
    release) xcode_configuration=Release ;;
    *) echo "$usage" >&2; exit 1 ;;
esac
[ $# -gt 0 ] && shift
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
cd "$here"
xcodebuild -target backbuffer -configuration $xcode_configuration -quiet \
    CONFIGURATION_BUILD_DIR="$here/build/$configuration" OTHER_CFLAGS="\$(inherited)$flags" $pixel $XCODEBUILD_SETTINGS
echo "built $here/build/$configuration/backbuffer.app"
