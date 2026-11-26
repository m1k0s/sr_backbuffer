#!/bin/bash
# Checks that the scenes draw what they did: builds the check driver (check.cpp) in each
# configuration and compares the hashes of its frames, a line per setting and scene, with
# golden/<configuration>.txt. profile has no golden file: it must hash as esp32 does.
#
#   tools/check/regression.sh [configuration ...]             fails, naming what changed
#   tools/check/regression.sh --update [configuration ...]    rewrites the golden files
#   tools/check/regression.sh --compare [REV] [configuration ...]
#
# All configurations by default (configurations.txt). After an intended change, --update and
# commit the golden files' diff with it. --compare shows what changed against REV, by default
# the last commit that changed golden/ (whose pixels the golden hashes are): it builds REV's
# library and scenes (lib/, apps/; or its library alone, with a note, if its scenes no longer
# build with this driver) beside the working tree's, finds the frames that differ, and writes
# up to 3 of each changed scene as PNGs (before, after, the pixels that changed in red) with
# an index.html, in build/regression/compare, beside REV's lib/ and apps/ (rev-<hash>, to
# diff against the working tree). Built with CC and CXX (cc and c++ by default) at -O2 without
# fused multiply-adds, so that every compiler draws the same pixels.
set -e
. "$(dirname "$0")/common.sh"
build=$here/build/regression

# A path as seen from where the script was started, when it's below there.
relative()
{
    case $1 in
        "$PWD"/*) echo "${1#"$PWD"/}" ;;
        *) echo "$1" ;;
    esac
}
cc=${CC:-cc}
cxx=${CXX:-c++}
flags="-O2 -ffp-contract=off -Wall -Wextra -Werror"

mode=check
rev=
why=
case $1 in
    --update) mode=update; shift ;;
    --compare)
        mode=compare
        shift
        if [ $# -gt 0 ] && ! flags_of "$1" >/dev/null 2>&1; then
            rev=$1
            shift
        fi
        if [ -z "$rev" ]; then
            rev=$(git -C "$repo" log -1 --format=%h -- tools/check/golden 2>/dev/null || true)
            why=" (the last commit to change golden/)"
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
    check_build "$build/$configuration" "$configuration" "$repo" "$cc" "$cxx" $flags &
    pids="$pids $!"
done
wait_all $pids

if [ $mode = compare ]; then
    if ! hash=$(git -C "$repo" rev-parse --short "$rev^{commit}" 2>/dev/null); then
        echo "--compare needs the repository's history, with $rev in it"
        exit 1
    fi
    rev=$hash
    old=$build/compare/rev-$rev
    rm -rf "$build/compare"
    mkdir -p "$old"
    git -C "$repo" archive "$rev" lib apps | tar -x -C "$old"
    echo "building $rev \"$(git -C "$repo" log -1 --format=%s "$rev")\"$why: its library and scenes"
    first=${configurations%% *}
    if ! check_build "$build/compare/$first/build" "$first" "$old" "$cc" "$cxx" $flags 2>/dev/null; then
        echo "$rev's scenes don't build with this driver: comparing its library with today's scenes"
        rm -rf "$old/apps"
        ln -s "$repo/apps" "$old/apps"
        check_build "$build/compare/$first/build" "$first" "$old" "$cc" "$cxx" $flags
    fi
    pids=
    for configuration in ${configurations#$first}; do
        check_build "$build/compare/$configuration/build" "$configuration" "$old" "$cc" "$cxx" $flags &
        pids="$pids $!"
    done
    wait_all $pids
    total=0
    for configuration in $configurations; do
        out=$build/compare/$configuration
        if ! "$out/build/check" --frames > "$out/old.txt"; then
            echo "$configuration: $rev fails the check driver (see above)"
            exit 1
        fi
        if ! "$build/$configuration/check" --frames > "$out/new.txt"; then
            echo "$configuration: the working tree fails the check driver (see above)"
            exit 1
        fi
        ids=$(paste -d ' ' "$out/old.txt" "$out/new.txt" | awk '$2 != $4 { print $1 }')
        count=$(echo "$ids" | grep -c . || true)
        total=$((total + count))
        echo "$configuration: $count frames differ from $rev"
        [ "$count" -gt 0 ] || continue
        # Up to 3 frames of each changed setting and scene.
        shown=$(echo "$ids" | awk -F/ 'seen[$1 "/" $2]++ < 3')
        mkdir -p "$out/old" "$out/new"
        "$out/build/check" --dump "$out/old" $shown >/dev/null
        "$build/$configuration/check" --dump "$out/new" $shown >/dev/null
    done
    [ $total -gt 0 ] || exit 0
    python3 -I "$here/compare.py" "$build/compare" $configurations
    rm -rf "$build/compare"/*/old "$build/compare"/*/new
    echo "see $(relative "$build/compare/index.html")"
    echo "$rev's lib/ and apps/ (to diff against the working tree): $(relative "$old")"
    exit 0
fi

echo "running $configurations"
for configuration in $configurations; do
    rm -f "$build/$configuration/failed"
    { "$build/$configuration/check" --hashes > "$build/$configuration/hashes.txt" || touch "$build/$configuration/failed"; } &
done
wait
failed=0
changed=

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
        changed="$changed $configuration"
        failed=1
    else
        echo "$configuration: unchanged"
    fi
done
if [ -n "$changed" ]; then
    echo "to see what changed: tools/check/regression.sh --compare$changed"
fi
exit $failed
