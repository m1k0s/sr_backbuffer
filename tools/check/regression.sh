#!/bin/bash
# Checks that the scenes draw what they did: builds the check driver (check.cpp) in each
# configuration and compares the hashes of its frames, a line per setting and scene, with
# golden/<configuration>.txt. profile has no golden file: it must hash as esp32 does.
#
#   tools/check/regression.sh [configuration ...]             fails, naming what changed
#   tools/check/regression.sh --update [configuration ...]    rewrites the golden files
#   tools/check/regression.sh --compare [REV] [configuration ...]
#
# All configurations by default (macos, esp32, pixel888, rasterizer0, rasterizer2, profile).
# After an intended change, --update and commit the golden files' diff with it. --compare builds
# the library (lib/) of REV (HEAD by default) beside the working tree's, with the same scenes,
# and writes the frames that differ, both versions, to build/regression/compare/<configuration>
# (the first 20 of each; PNG where sips is, PPM elsewhere). Built with CC and CXX (cc and c++
# by default) at -O2 without fused multiply-adds, so that every compiler draws the same pixels.
set -e
. "$(dirname "$0")/common.sh"
build=$here/build/regression
cc=${CC:-cc}
cxx=${CXX:-c++}
flags="-O2 -ffp-contract=off -Wall -Wextra -Werror"

mode=check
rev=
case $1 in
    --update) mode=update; shift ;;
    --compare)
        mode=compare
        shift
        if [ $# -gt 0 ] && ! flags_of "$1" >/dev/null 2>&1; then
            rev=$1
            shift
        fi
        rev=${rev:-HEAD}
        ;;
    -*) sed -n '2,/^set -e/p' "$0" | sed '$d' | sed 's/^# \{0,1\}//' >&2; exit 2 ;;
esac
configurations=${*:-$all_configurations}
for configuration in $configurations; do
    flags_of "$configuration" >/dev/null
done

echo "building $configurations"
pids=
for configuration in $configurations; do
    check_build "$build/$configuration" "$configuration" "$repo/lib" "$cc" "$cxx" $flags &
    pids="$pids $!"
done
wait_all $pids

if [ $mode = compare ]; then
    old_lib=$build/compare/lib
    rm -rf "$build/compare"
    mkdir -p "$old_lib"
    git -C "$repo" archive "$rev" lib | tar -x -C "$build/compare"
    pids=
    for configuration in $configurations; do
        check_build "$build/compare/$configuration/build" "$configuration" "$old_lib" "$cc" "$cxx" $flags &
        pids="$pids $!"
    done
    wait_all $pids
    total=0
    for configuration in $configurations; do
        out=$build/compare/$configuration
        if ! "$out/build/check" --frames > "$out/old.txt"; then
            echo "$configuration: $rev's library fails the check driver (see above)"
            exit 1
        fi
        if ! "$build/$configuration/check" --frames > "$out/new.txt"; then
            echo "$configuration: the working tree's library fails the check driver (see above)"
            exit 1
        fi
        ids=$(paste -d ' ' "$out/old.txt" "$out/new.txt" | awk '$2 != $4 { print $1 }')
        count=$(echo "$ids" | grep -c . || true)
        total=$((total + count))
        echo "$configuration: $count frames differ from $rev"
        [ "$count" -gt 0 ] || continue
        first=$(echo "$ids" | head -20)
        mkdir -p "$out/old" "$out/new"
        "$out/build/check" --dump "$out/old" $first >/dev/null
        "$build/$configuration/check" --dump "$out/new" $first >/dev/null
        echo "$first" | sed 's/^/  /'
        if command -v sips >/dev/null; then
            for ppm in "$out"/old/*.ppm "$out"/new/*.ppm; do
                sips -s format png "$ppm" --out "${ppm%.ppm}.png" >/dev/null && rm "$ppm"
            done
        fi
    done
    [ $total -eq 0 ] || echo "frames: $build/compare/<configuration>/{old,new}"
    exit 0
fi

echo "running $configurations"
for configuration in $configurations; do
    rm -f "$build/$configuration/failed"
    { "$build/$configuration/check" --hashes > "$build/$configuration/hashes.txt" || touch "$build/$configuration/failed"; } &
done
wait
failed=0

for configuration in $configurations; do
    hashes=$build/$configuration/hashes.txt
    if [ -f "$build/$configuration/failed" ]; then
        echo "$configuration: the check driver failed (see above)"
        failed=1
        continue
    fi
    if [ "$configuration" = profile ]; then
        expected=$build/esp32/hashes.txt
        [ -f "$expected" ] || expected=$here/golden/esp32.txt
        if ! diff -q "$expected" "$hashes" >/dev/null; then
            echo "profile: draws differently from esp32:"
            diff "$expected" "$hashes" | sed -n 's/^> /  /p'
            failed=1
        fi
        continue
    fi
    golden=$here/golden/$configuration.txt
    if [ $mode = update ]; then
        mkdir -p "$here/golden"
        cp "$hashes" "$golden"
        echo "$configuration: $(wc -l < "$golden" | tr -d ' ') hashes written"
    elif [ ! -f "$golden" ]; then
        echo "$configuration: no golden file (run with --update)"
        failed=1
    elif ! diff -q "$golden" "$hashes" >/dev/null; then
        echo "$configuration: changed (setting, scene):"
        diff "$golden" "$hashes" | sed -n 's/^> \([^ ]*\) \([^ ]*\) .*/  \1 \2/p'
        failed=1
    else
        echo "$configuration: unchanged"
    fi
done
exit $failed
