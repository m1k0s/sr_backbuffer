#!/bin/sh
# Builds and runs a Linux app, on the display in DISPLAY:
#   platforms/linux/run.sh [debug|release] [app] [-j N] [compiler flags...]
# (release by default; the app is the test app, demo, by default), e.g. run.sh debug
# -DTEST_NUKLEAR=1 or run.sh hello_2d_world. It is build.sh --run, which builds first, so give
# it the flags every time: a run without them replaces a build made with them.
exec "$(cd "$(dirname "$0")" && pwd)/build.sh" --run "$@"
