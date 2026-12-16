#!/bin/sh
# Builds and opens a macOS app:
#   platforms/macos/run.sh [debug|release] [app] [-j N] [compiler flags...]
# (release by default; the app is the test app, demo, by default), e.g. run.sh debug
# -DTEST_NUKLEAR=1 or run.sh hello_2d_world. It is build.sh --run, which builds first, so give
# it the flags every time: a run without them replaces a build made with them. The app is
# opened with open, which brings it to the front (a process started from a shell isn't).
exec "$(cd "$(dirname "$0")" && pwd)/build.sh" --run "$@"
