#!/bin/bash
pushd $(dirname "$0") >/dev/null
xcodebuild -target backbuffer -configuration Release -quiet
RESULT=$?
popd >/dev/null
exit $RESULT
