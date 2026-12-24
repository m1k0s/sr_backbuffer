#!/bin/sh
# Builds a Linux app:
#   platforms/linux/build.sh [debug|release] [app] [-j N] [--trace | --tracy DIR] [compiler flags...]   (-h: usage)
# (release by default) into platforms/linux/build/<configuration>/<app>, e.g.
# build.sh debug -DTEST_NUKLEAR=1. The app is a folder in apps/, the test app (demo, whose
# executable is backbuffer) by default; its resources/ go beside it as <app>_resources.
# tools/build/build.c does the work (its top says how): it needs a C and C++ compiler (CC and
# CXX; CFLAGS adds flags) and libx11-dev and libxext-dev, and uses libxrender-dev
# (LINUX_XRENDER=0 to scale on the CPU) and libxi-dev where installed. SR_JOBS or -j the
# compiles at once.
here=$(cd "$(dirname "$0")" && pwd)
build=$("$here/../../tools/build/bootstrap.sh") || exit 1
exec "$build" linux "$@"
