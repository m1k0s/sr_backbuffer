#!/bin/bash
# Measures how much of sr_backbuffer.h and mesh_3d.h the scenes, the Nuklear demo and the perf
# suite run, with clang's source-based coverage: clang, llvm-profdata and llvm-cov, Xcode's on
# macOS (found with xcrun), the PATH's elsewhere (Debian and Ubuntu: apt install clang llvm).
#
#   tools/coverage/coverage.sh [configuration ...]
#
# Builds the driver (coverage.cpp) in each configuration (all of them by default: macos, esp32,
# pixel888, rasterizer0, rasterizer2, profile), runs them at the same time, then prints each
# one's llvm-cov report and, merged across them, the lines covered, the functions none runs
# and the uncovered stretches inside the rest (report.py). Everything goes to
# tools/coverage/build/<configuration>: the profile, an lcov file and an HTML report
# (html/index.html). A run takes a minute or two.
set -e

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
build=$here/build
clang=clang     # on macOS, the /usr/bin shims, which add the SDK
clangxx=clang++
if command -v xcrun >/dev/null; then
    profdata=$(xcrun --find llvm-profdata)
    cov=$(xcrun --find llvm-cov)
else
    profdata=llvm-profdata
    cov=llvm-cov
fi

# The defines of each configuration.
flags_of()
{
    case $1 in
        macos) echo "-DSR_PIXEL_565 -DMESH_3D_PERSPECTIVE_CORRECTION=1" ;;
        esp32) echo "-DSR_PIXEL_565_SWAP16 -DMESH_3D_PERSPECTIVE_CORRECTION=0" ;;
        pixel888) echo "-DSR_PIXEL_888" ;;
        rasterizer0) echo "-DSR_PIXEL_565 -DSR_TRIANGLE_RASTERIZER=0" ;;
        rasterizer2) echo "-DSR_PIXEL_565 -DSR_TRIANGLE_RASTERIZER=2" ;;
        profile) echo "-DSR_PIXEL_565_SWAP16 -DMESH_3D_PERSPECTIVE_CORRECTION=0 -DMESH_3D_PROFILE=1 -DMESH_3D_PROFILE_COUNTERS=1" ;;
        *) echo "unknown configuration: $1" >&2; exit 1 ;;
    esac
}

configurations=${*:-macos esp32 pixel888 rasterizer0 rasterizer2 profile}
sources="$repo/apps/demo/*.c $repo/lib/nuklear/nuklear_backbuffer.c $repo/external/Nuklear-4.13.4/demo/demo.c
    $here/platform_host.c $repo/platforms/posix/platform_posix.c"
shared=$(sed -e '/^#/d' -e '/^$/d' -e "s|^-I|-I$repo/|" "$repo/platforms/desktop/build_flags.txt")
headers="$repo/lib/backbuffer/sr_backbuffer.h $repo/lib/mesh_3d/mesh_3d.h"

for configuration in $configurations; do
    out=$build/$configuration
    rm -rf "$out"
    mkdir -p "$out"
    common="-O1 -g -fprofile-instr-generate -fcoverage-mapping $shared $(flags_of $configuration)"
    echo "building $configuration"
    for source in $sources; do
        "$clang" -std=gnu99 -c $common -o "$out/$(basename "$source" .c).o" "$source"
    done
    "$clangxx" -std=c++14 -c $common -o "$out/coverage.o" "$here/coverage.cpp"
    "$clangxx" -fprofile-instr-generate -o "$out/coverage" "$out"/*.o
done

echo "running $configurations"
for configuration in $configurations; do
    LLVM_PROFILE_FILE="$build/$configuration/coverage.profraw" "$build/$configuration/coverage" &
done
wait

lcovs=
for configuration in $configurations; do
    out=$build/$configuration
    "$profdata" merge -o "$out/coverage.profdata" "$out/coverage.profraw"
    "$cov" export -format=lcov "$out/coverage" -instr-profile="$out/coverage.profdata" $headers > "$out/coverage.lcov"
    "$cov" show -format=html -output-dir="$out/html" "$out/coverage" -instr-profile="$out/coverage.profdata" $headers
    echo
    echo "== $configuration"
    "$cov" report "$out/coverage" -instr-profile="$out/coverage.profdata" $headers | sed "s|$repo/||"
    lcovs="$lcovs $out/coverage.lcov"
done

echo
python3 -I "$here/report.py" "$repo" $lcovs
