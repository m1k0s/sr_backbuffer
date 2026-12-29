#!/bin/bash
# Builds the two libraries that the Unity package loads, for this Mac's processor, with asserts, which
# assert.h turns into messages:
#
#   build/libsr_view.dylib     the live view's, in a board's RGB565: sr_view.c and the headers in lib/
#   build/libsr_unity.dylib    the C# bindings', in XRGB8888: sr_unity.c, generated/exports.c and the
#                              same headers. The bindings are made again first (make_bindings.py), as
#                              they hold the layouts of the headers' structs.
#
# An open live view loads its new one at once, and the scripts are reloaded for the bindings' when
# Unity next has the focus.
#
#   unity_exporter/native/build.sh
set -e
cd "$(dirname "$0")/../.."
out=unity_exporter/native/build
unity_exporter/native/make_bindings.py
program=$(tools/build/bootstrap.sh)
library() # NAME PIXEL_FORMAT SOURCES..., exporting NAME's functions and no others
{
    local name=$1 format=$2
    shift 2
    "$program" objects --out $out/$name -D$format -Iunity_exporter/native \
        apps/shared/sr_{backbuffer,3d,3d_scene,assets}_implementation.c "$@"
    cc -dynamiclib -Wl,-exported_symbol,"_$name"'_*' -o $out/lib$name.new $out/$name/*.o
    # Moved into place, as writing over a library that is loaded kills the program that has it.
    mv $out/lib$name.new $out/lib$name.dylib
}
library sr_view SR_PIXEL_RGB565 unity_exporter/native/sr_view.c &
library sr_unity SR_PIXEL_XRGB8888 -DSR_ASSETS_WRITER=1 unity_exporter/native/sr_unity.c unity_exporter/native/generated/exports.c
wait $!
