#!/bin/bash
pushd $(dirname "$0") >/dev/null
xcodebuild -target SDL2-backbuffer -configuration Release
popd >/dev/null
