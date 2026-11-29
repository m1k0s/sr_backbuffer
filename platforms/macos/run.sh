#!/bin/sh
# Builds and opens a macOS app:
#   platforms/macos/run.sh [debug|release] [app] [compiler flags...]
# (release by default; the app is the test app, demo, by default), e.g. run.sh debug
# -DTEST_NUKLEAR=1 or run.sh release hello_2d_world. It always builds first (see
# build.sh, which takes the same arguments), so give it the flags every time: a run without
# them replaces a build made with them. The app is opened with open, which brings it to the
# front (a process started from a shell isn't).
set -e
here=$(cd "$(dirname "$0")" && pwd)
configuration=${1:-release}
target=backbuffer
case $2 in
    -*|''|demo) ;;
    *) target=$2 ;;
esac
"$here/build.sh" "$@"
open "$here/build/$configuration/$target.app"
