#!/bin/sh
# Builds and opens the macOS app:
#   platforms/macos/run.sh [debug|release] [compiler flags...]
# (release by default), e.g. run.sh debug -DTEST_NUKLEAR=1. It always builds first (see
# build.sh, which takes the same arguments), so give it the flags every time: a run without
# them replaces a build made with them. The app is opened with open, which brings it to the
# front (a process started from a shell isn't).
set -e
here=$(cd "$(dirname "$0")" && pwd)
configuration=${1:-release}
"$here/build.sh" "$@"
open "$here/build/$configuration/backbuffer.app"
