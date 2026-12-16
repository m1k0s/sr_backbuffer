#!/bin/sh
# The compiler build.sh gives xcodebuild (its CC setting) when ccache is on PATH: ccache before
# the toolchain's clang, which build.sh finds once and passes in SR_CLANG.
exec ccache "$SR_CLANG" "$@"
