#!/bin/bash
pushd $(dirname "$0") >/dev/null
./build_release.sh
open ./build/Release/SDL2-backbuffer.app
popd >/dev/null
