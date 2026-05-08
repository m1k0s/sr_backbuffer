#!/bin/bash -x
pushd $(dirname "$0") >/dev/null
xcodebuild -target SDL2-backbuffer -configuration Debug
popd >/dev/null
