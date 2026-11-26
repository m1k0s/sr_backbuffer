#!/bin/bash
# Measures how much of sr_backbuffer.h and mesh_3d.h the check driver's frames (check.cpp: every
# scene, the Nuklear demo) and the perf suite run, with clang's source-based coverage: clang,
# llvm-profdata and llvm-cov, Xcode's on macOS (found with xcrun), the PATH's elsewhere (Debian
# and Ubuntu: apt install clang llvm).
#
#   tools/check/coverage.sh [configuration ...]
#
# Builds the driver in each configuration (all of them by default: macos, esp32, affine,
# pixel888, rasterizer0, rasterizer2, profile), runs them at the same time, then prints each
# one's llvm-cov report and, merged across them, the lines covered, the functions none runs and
# the uncovered stretches inside the rest (report.py). Everything goes to tools/check/build/coverage/
# <configuration>: the profile, an lcov file and an HTML report (html/index.html). A run takes a
# few minutes.
set -e
. "$(dirname "$0")/common.sh"
build=$here/build/coverage
if command -v xcrun >/dev/null; then
    profdata=$(xcrun --find llvm-profdata)
    cov=$(xcrun --find llvm-cov)
else
    profdata=llvm-profdata
    cov=llvm-cov
fi
configurations=${*:-$all_configurations}
headers="$repo/lib/backbuffer/sr_backbuffer.h $repo/lib/mesh_3d/mesh_3d.h"

echo "building $configurations"
pids=
for configuration in $configurations; do
    # clang: on macOS, the /usr/bin shims, which add the SDK.
    check_build "$build/$configuration" "$configuration" "$repo" clang clang++ -O1 -g -fprofile-instr-generate -fcoverage-mapping &
    pids="$pids $!"
done
wait_all $pids

echo "running $configurations"
pids=
for configuration in $configurations; do
    LLVM_PROFILE_FILE="$build/$configuration/coverage.profraw" "$build/$configuration/check" &
    pids="$pids $!"
done
wait_all $pids

lcovs=
for configuration in $configurations; do
    out=$build/$configuration
    "$profdata" merge -o "$out/coverage.profdata" "$out/coverage.profraw"
    "$cov" export -format=lcov "$out/check" -instr-profile="$out/coverage.profdata" $headers > "$out/coverage.lcov"
    "$cov" show -format=html -output-dir="$out/html" "$out/check" -instr-profile="$out/coverage.profdata" $headers
    echo
    echo "== $configuration"
    "$cov" report "$out/check" -instr-profile="$out/coverage.profdata" $headers | sed "s|$repo/||"
    lcovs="$lcovs $out/coverage.lcov"
done

echo
python3 -I "$here/report.py" "$repo" $lcovs
