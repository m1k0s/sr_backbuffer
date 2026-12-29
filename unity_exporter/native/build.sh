#!/bin/bash
# Builds the libraries that the Unity package loads, for both of a Mac's processors, into the package:
#
#   package/Native~/libsr_view.dylib      the live view's, in a board's RGB565: sr_view.c and the
#                                         headers in lib/
#   package/Runtime/Plugins/              the C# bindings', in XRGB8888: sr_unity.c, sr_unity_3d.c,
#                                         generated/exports.c, the desktops' thread_pool.c and the
#                                         same headers
#       libsr_unity_development.dylib     with asserts: the editor's and Development Builds'
#       libsr_unity.dylib                 without: other players'
#
# The asserts are assert.h's, which turns them into messages. The bindings are made again first
# (make_bindings.py), as they hold the layouts of the headers' structs. Git ignores the libraries and
# their .meta files, which plugins/ has: Unity deletes a .meta file whose library isn't built yet.
#
# An open live view loads its new one at once, and the scripts are reloaded for the bindings' when
# Unity next has the focus.
#
#   unity_exporter/native/build.sh
set -e
cd "$(dirname "$0")/../.."
native=unity_exporter/native
package=unity_exporter/package
out=$native/build
# The oldest macOS that Unity 2022.3's players run on, for each processor.
targets="arm64-apple-macos11 x86_64-apple-macos10.13"
$native/make_bindings.py
program=$(tools/build/bootstrap.sh)
mkdir -p $out $package/Native~ $package/Runtime/Plugins

compile() # TARGET LIBRARY PREFIX ARGUMENTS..., exporting the functions whose names start with PREFIX and no others
{
    local target=$1 library=$2 prefix=$3 folder=$out/$2/$1
    shift 3
    # Only what is compiled here is linked, not what an earlier build left.
    rm -f $folder/*.o
    "$program" objects --out $folder --target=$target -I$native \
        apps/shared/sr_{backbuffer,3d_scene,assets}_implementation.c "$@"
    cc -dynamiclib --target=$target -Wl,-x -Wl,-install_name,@rpath/$library.dylib \
        -Wl,-exported_symbol,"_$prefix"'_*' -o $folder/$library.dylib $folder/*.o
}

library() # FOLDER LIBRARY PREFIX ARGUMENTS..., as compile()
{
    local folder=$1 library=$2 target pids= pid files=
    shift
    for target in $targets; do
        compile $target "$@" &
        pids="$pids $!"
        files="$files $out/$library/$target/$library.dylib"
    done
    for pid in $pids; do wait $pid; done
    lipo -create -output $out/$library.new $files
    codesign --force --sign - $out/$library.new 2> /dev/null   # The linker signs arm64's half alone.
    # Moved into place, as writing over a library that is loaded kills the program that has it.
    mv $out/$library.new $folder/$library.dylib
}

# sr_3d.h's implementation is in sr_unity_3d.c for the bindings, and on its own for the live view.
unity="sr_unity -DSR_PIXEL_XRGB8888 -DSR_ASSETS_WRITER=1 $native/sr_unity.c $native/sr_unity_3d.c $native/generated/exports.c platforms/desktop/thread_pool.c"
library $package/Native~ libsr_view sr_view -DSR_PIXEL_RGB565 $native/sr_view.c apps/shared/sr_3d_implementation.c &
view=$!
library $package/Runtime/Plugins libsr_unity_development $unity &
development=$!
library $package/Runtime/Plugins libsr_unity $unity -DNDEBUG=1
wait $view
wait $development
cp $native/plugins/Plugins.meta $package/Runtime/
cp $native/plugins/*.dylib.meta $package/Runtime/Plugins/
