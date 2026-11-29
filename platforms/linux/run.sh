#!/bin/sh
# Builds and runs a Linux app, on the display in DISPLAY:
#   platforms/linux/run.sh [debug|release] [app] [compiler flags...]
# (release by default; the app is the test app, demo, by default), e.g. run.sh debug
# -DTEST_NUKLEAR=1 or run.sh release hello_2d_world. It always builds first (see
# build.sh, which takes the same arguments and CFLAGS), so give it the flags every time: a run
# without them replaces a build made with them.
set -e
here=$(cd "$(dirname "$0")" && pwd)
configuration=${1:-release}
executable=backbuffer
case $2 in
    -*|''|demo) ;;
    *) executable=$2 ;;
esac
"$here/build.sh" "$@"
echo "running $configuration build, with:${CFLAGS:+ $CFLAGS}$( [ $# -gt 1 ] && shift && echo " $*" )"
exec "$here/build/$configuration/$executable"
