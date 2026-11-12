#!/bin/bash
pushd $(dirname "$0") >/dev/null
./build_release.sh
RESULT=$?
if [ $? -eq 0 ]; then
    open ./build/Release/SDL2-backbuffer.app
    RESULT=$?
fi
popd >/dev/null
exit $RESULT
