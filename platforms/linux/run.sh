#!/bin/sh
# Builds and runs the Linux app, on the display in DISPLAY:
#   platforms/linux/run.sh [debug|release] [compiler flags...]
# (release by default), e.g. run.sh debug -DTEST_NUKLEAR=1. It always builds first (see
# build.sh, which takes the same arguments and CFLAGS), so give it the flags every time: a run
# without them replaces a build made with them.
set -e
here=$(cd "$(dirname "$0")" && pwd)
configuration=${1:-release}
"$here/build.sh" "$@"
echo "running $configuration build, with:${CFLAGS:+ $CFLAGS}$( [ $# -gt 1 ] && shift && echo " $*" )"
exec "$here/build/$configuration/backbuffer"
