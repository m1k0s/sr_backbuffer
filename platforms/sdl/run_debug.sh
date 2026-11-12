#!/bin/bash
pushd $(dirname "$0") >/dev/null
./build_debug.sh
RESULT=$?
if [ $RESULT -eq 0 ]; then
    open ./build/Debug/SDL2-backbuffer.app
    RESULT=$?
fi
popd >/dev/null
exit $RESULT
