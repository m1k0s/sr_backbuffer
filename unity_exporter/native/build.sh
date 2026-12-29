#!/bin/bash
# Builds the live view's library, build/libsr_view.dylib: sr_view.c and the headers in lib/, for this
# Mac's processor, with asserts, which assert.h turns into messages. An open live view loads the new
# one at once.
#
#   unity_exporter/native/build.sh
set -e
cd "$(dirname "$0")/../.."
out=unity_exporter/native/build
program=$(tools/build/bootstrap.sh)
"$program" objects --out $out/objects -DSR_PIXEL_RGB565 -Iunity_exporter/native \
    apps/shared/sr_{backbuffer,3d,3d_scene,assets}_implementation.c unity_exporter/native/sr_view.c
cc -dynamiclib -Wl,-exported_symbol,'_sr_view_*' -o $out/libsr_view.new $out/objects/*.o
# Moved into place, as writing over a library that is loaded kills the program that has it.
mv $out/libsr_view.new $out/libsr_view.dylib
