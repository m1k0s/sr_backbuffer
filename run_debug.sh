#!/bin/bash -x
pushd $(dirname "$0") >/dev/null
./build_debug.sh
open ./build/Debug/SDL2-backbuffer.app
popd >/dev/null
