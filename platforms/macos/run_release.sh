#!/bin/bash
pushd $(dirname "$0") >/dev/null
./build_release.sh
RESULT=$?
if [ $RESULT -eq 0 ]; then
    open ./build/Release/backbuffer.app
    RESULT=$?
fi
popd >/dev/null
exit $RESULT
