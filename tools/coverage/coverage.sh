#!/bin/bash
# Measures how much of sr_backbuffer.h and mesh_3d.h the scenes, the Nuklear demo and the perf
# suite run, with clang's source-based coverage (macOS: Xcode's clang, llvm-profdata, llvm-cov).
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
clang=clang     # the /usr/bin shims, which add the SDK
clangxx=clang++
profdata=$(xcrun --find llvm-profdata)
cov=$(xcrun --find llvm-cov)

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
sources="$repo/apps/demo/sr_backbuffer_implementation.c $repo/apps/demo/fonts.c $repo/apps/demo/tests.c $repo/apps/demo/tests_fixed.c
    $repo/apps/demo/tests_3d.c $repo/apps/demo/tests_3d_scene.c $repo/apps/demo/tests_3d_teapot.c $repo/apps/demo/tests_3d_shading.c $repo/apps/demo/tests_3d_materials.c $repo/apps/demo/tests_perf.c $repo/apps/demo/tests_nuklear_backend.c $repo/apps/demo/crash.c
    $repo/apps/demo/cube.c $repo/apps/demo/buckyball.c $repo/apps/demo/utah_teapot.c $repo/lib/nuklear/nuklear_backbuffer.c $repo/external/Nuklear-4.13.4/demo/demo.c
    $here/platform_host.c $repo/platforms/posix/platform_posix.c"
headers="$repo/lib/backbuffer/sr_backbuffer.h $repo/lib/mesh_3d/mesh_3d.h"

for configuration in $configurations; do
    out=$build/$configuration
    rm -rf "$out"
    mkdir -p "$out"
    common="-O1 -g -fprofile-instr-generate -fcoverage-mapping -I$repo/apps/demo -I$repo/platforms/common -I$repo/lib/mesh_3d -I$repo/lib/fonts -I$repo/lib/backbuffer -I$repo/lib/nuklear
        -I$repo/external/Nuklear-4.13.4 -I$repo/platforms/macos/src $(flags_of $configuration)"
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
