#!/bin/bash
# Builds the libraries that the Unity package loads, into the package, on a Mac for both of its
# processors or on Linux for its own. On Windows, build.bat does.
#
#   package/Native~/libsr_view            the live view's, in a board's RGB565: sr_view.c and the
#                                         headers in lib/
#   package/Runtime/Plugins/              the C# bindings': sr_unity.c, sr_unity_3d.c,
#                                         generated/exports.c, the desktops' thread_pool.c and the
#                                         same headers
#       libsr_unity_development           in XRGB8888, with asserts: the editor's and Development Builds'
#       libsr_unity                       without: other players'
#       libsr_unity_rgb565_development    the same two in RGB565, for a project that defines
#       libsr_unity_rgb565                SR_PIXEL_RGB565
#   package/Runtime/Source/               sr_unity_source.h, the bindings' again as one source, joined
#                                         from sr_unity_source.c: IL2CPP compiles it into the players
#                                         of iOS, Android and the Web
#
# They end in .dylib on a Mac and in .so on Linux; Windows' are sr_view.dll and so on. The asserts are
# assert.h's, which turns them into messages. The bindings are made again first (make_bindings.py), as
# they hold the layouts of the headers' structs: on Linux, if it has clang. Git ignores the libraries
# and their .meta files, which plugins/ has: Unity deletes a .meta file whose library isn't built yet.
#
# An open live view loads its new one at once, and the scripts are reloaded for the bindings' when
# Unity next has the focus.
#
#   unity_exporter/native/build.sh [--remote]
#
# --remote, from a Mac, builds Linux's on debian and Windows' in its VM too, from this working tree
# (remote.sh), and puts them beside the Mac's: package.sh --remote packs them all, and the Mac's Unity
# can then build players for the three.
set -e
cd "$(dirname "$0")/../.."
native=unity_exporter/native
package=unity_exporter/package
out=$native/build
system=$(uname)
remote=false
case $1 in
    --remote) remote=true ;;
    "") ;;
    *) echo "usage: $native/build.sh [--remote]" >&2; exit 2 ;;
esac
case $system in
    # The oldest macOS that Unity 2022.3's players run on, for each processor.
    Darwin) end=dylib targets="arm64-apple-macos11 x86_64-apple-macos10.13" ;;
    Linux) end=so targets=$(uname -m) ;;
    *) echo "build.sh: macOS or Linux (build.bat on Windows)" >&2; exit 2 ;;
esac
if [ $system = Darwin ] || command -v clang > /dev/null; then $native/make_bindings.py; fi
others=
if $remote; then
    . $native/remote.sh
    remote_build &
    others=$!
fi
program=$(tools/build/bootstrap.sh)
mkdir -p $out $package/Native~ $package/Runtime/Plugins

compile() # TARGET LIBRARY ARGUMENTS..., exporting what the sources say (SR_UNITY_EXPORT) and no more
{
    local target=$1 library=$2 folder=$out/$2/$1
    shift 2
    # Only what is compiled here is linked, not what an earlier build left.
    rm -f $folder/*.o
    local sources="apps/shared/sr_backbuffer_implementation.c apps/shared/sr_3d_scene_implementation.c apps/shared/sr_assets_implementation.c"
    if [ $system = Darwin ]; then
        "$program" objects --out $folder --target=$target -fvisibility=hidden -I$native $sources "$@"
        cc -dynamiclib --target=$target -Wl,-x -Wl,-install_name,@rpath/$library.$end -o $folder/$library.$end $folder/*.o
    else
        "$program" objects --out $folder -fPIC -fvisibility=hidden -I$native $sources "$@"
        ${CC:-cc} -shared -pthread -s -Wl,-z,defs -Wl,-soname,$library.$end -o $folder/$library.$end $folder/*.o
    fi
}

library() # FOLDER LIBRARY ARGUMENTS..., as compile()
{
    local folder=$1 library=$2 target pids= pid files=
    shift
    for target in $targets; do
        compile $target "$@" &
        pids="$pids $!"
        files="$files $out/$library/$target/$library.$end"
    done
    for pid in $pids; do wait $pid; done
    if [ $system = Darwin ]; then
        lipo -create -output $out/$library.new $files
        codesign --force --sign - $out/$library.new 2> /dev/null   # The linker signs arm64's half alone.
    else
        cp $files $out/$library.new
    fi
    # Moved into place, as writing over a library that is loaded kills the program that has it.
    mv $out/$library.new $folder/$library.$end
}

# sr_3d.h's implementation is in sr_unity_3d.c for the bindings, and on its own for the live view.
library $package/Native~ libsr_view -DSR_PIXEL_RGB565 $native/sr_view.c apps/shared/sr_3d_implementation.c &
builds=$!
unity="-DSR_ASSETS_WRITER=1 $native/sr_unity.c $native/sr_unity_3d.c $native/generated/exports.c platforms/desktop/thread_pool.c"
for format in "libsr_unity -DSR_PIXEL_XRGB8888" "libsr_unity_rgb565 -DSR_PIXEL_RGB565"; do
    library $package/Runtime/Plugins ${format% *}_development ${format#* } $unity &
    builds="$builds $!"
    library $package/Runtime/Plugins ${format% *} ${format#* } $unity -DNDEBUG=1 &
    builds="$builds $!"
done
for build in $builds; do wait $build; done
cp $native/plugins/Plugins.meta $package/Runtime/
cp $native/plugins/*.$end.meta $package/Runtime/Plugins/
"$program" join --out $package/Runtime/Source/sr_unity_source.h -I$native $native/sr_unity_source.c
cp $native/plugins/sr_unity_source.h.meta $package/Runtime/Source/
# Only that it compiles, each way: in one source, the files' own names can clash.
for source in $package/Runtime/Source/*.c; do ${CC:-cc} -fsyntax-only -Wall -Wno-unused-function -Werror $source; done
if [ -n "$others" ]; then wait $others; fi
