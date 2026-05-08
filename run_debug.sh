#!/bin/bash -x
pushd $(dirname "$0") >/dev/null
open ./build/Debug/SDL2-backbuffer.app
popd >/dev/null
