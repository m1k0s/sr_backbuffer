#!/bin/sh
# Builds and runs the Linux app: platforms/linux/run.sh [debug|release] (release by default),
# on the display in DISPLAY.
set -e
here=$(cd "$(dirname "$0")" && pwd)
configuration=${1:-release}
"$here/build.sh" "$configuration"
exec "$here/build/$configuration/backbuffer"
