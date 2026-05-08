#!/bin/bash
pushd $(dirname "$0") >/dev/null
open ./build/Release/SDL2-backbuffer.app
popd >/dev/null
