#!/bin/bash
# Checks that the scenes draw what they did: builds the check driver (check.cpp) in each
# configuration and compares the hashes of its frames, a line per setting and scene, with
# golden/<configuration>.txt. profile has no golden file: it must hash as esp32 does.
#
#   tools/check/regression.sh [configuration ...]             fails, naming what changed
#   tools/check/regression.sh --update [configuration ...]    rewrites the golden files
#   tools/check/regression.sh --compare [REV] [configuration ...]
#   tools/check/regression.sh --counters [scene ...]          what sr_3d.h counts, per scene
#   tools/check/regression.sh --sanitize [configuration ...]  the check, under ASan and UBSan
#
# All configurations by default (configurations.txt). After an intended change, --update and
# commit the golden files' diff with it. --compare shows what changed against REV, by default
# the last commit that changed golden/ (whose pixels the golden hashes are): it builds REV's
# library and scenes (lib/, apps/; with a note, its library alone if its scenes no longer build
# with this driver, or REV's own driver if this one needs API REV lacks) beside the working
# tree's, finds the frames that differ (matched by id; frames only one side draws are listed by
# scene), and writes up to 3 of each changed scene as PNGs (before, after, the pixels that
# changed in red), and up to 3 of each scene only the working tree draws, alone, with an
# index.html, in build/regression/compare, beside REV's source
# (rev-<hash>, to diff against the working tree). --counters builds the profile configuration
# and prints, a line per setting and scene that draws meshes, its frames and sr_3d.h's profile
# counters summed over them (clip_left to clip_near: the triangles each plane cut). Built with CC and CXX (cc and c++ by
# default) at -O2 without fused multiply-adds, so that every compiler draws the same pixels.
# --sanitize builds into build/sanitize with AddressSanitizer and UndefinedBehaviorSanitizer,
# stopping at the first error: a stale pointer, an overrun or a leak (where the platform finds
# leaks) fails it even when the pixels come out the same. ubsan.supp lists the undefined
# behaviour known and filed.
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
    --sanitize)
        shift
        build=$here/build/sanitize
        # GCC's -Wstringop-overflow misfires on ASan's instrumentation (in Nuklear's charts);
        # clang has no such warning, so it's told to ignore the name.
        flags="$flags -fsanitize=address,undefined -fno-omit-frame-pointer -Wno-unknown-warning-option -Wno-stringop-overflow"
        # Recoverable checks, so that the suppressions apply, halting at the first other one.
        export UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1:suppressions=$here/ubsan.supp"
        ;;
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
    --counters)
        shift
        check_build "$build" "$repo" "$cc" "$cxx" profile $flags
        # Every scene's lines, or those of the scenes named (the second field).
        "$build/profile/check" --counters | awk -v names=" $* " 'names == "  " || index(names, " " $2 " ")'
        exit "${PIPESTATUS[0]}"
        ;;
    -*) sed -n '2,/^set -e/p' "$0" | sed '$d' | sed 's/^# \{0,1\}//' >&2; exit 2 ;;
esac
configurations=${*:-$all_configurations}
for configuration in $configurations; do
    flags_of "$configuration" >/dev/null
done

echo "building $configurations"
check_build "$build" "$repo" "$cc" "$cxx" "$configurations" $flags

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
    oldbuild=$build/compare/build
    # REV's library and scenes with this driver; else its library with today's scenes; else,
    # when this driver uses API REV's library lacks, REV's own driver and everything it builds
    # from (repo set to REV's tree for check_build alone). Frames are matched by id, so the two
    # drivers may draw different frames.
    if ! check_build "$oldbuild" "$old" "$cc" "$cxx" "$first" $flags 2>/dev/null; then
        rm -rf "$old/apps" "$oldbuild"
        ln -s "$repo/apps" "$old/apps"
        if check_build "$oldbuild" "$old" "$cc" "$cxx" "$first" $flags 2>/dev/null; then
            echo "$rev's scenes don't build with this driver: comparing its library with today's scenes"
        else
            echo "$rev's library doesn't build with this driver: building $rev's own driver"
            rm -rf "$old" "$oldbuild"
            mkdir -p "$old"
            git -C "$repo" archive "$rev" lib apps platforms external tools/check | tar -x -C "$old"
            if ! (repo=$old; check_build "$oldbuild" "$old" "$cc" "$cxx" "$first" $flags); then
                echo "$rev can't be compared: its own driver doesn't build either (see above)."
                echo "--compare HEAD shows what the working tree's changes did."
                exit 1
            fi
        fi
    fi
    if [ -f "$old/tools/check/check.cpp" ]; then
        (repo=$old; check_build "$oldbuild" "$old" "$cc" "$cxx" "$configurations" $flags)
    else
        check_build "$oldbuild" "$old" "$cc" "$cxx" "$configurations" $flags
    fi
    total=0
    for configuration in $configurations; do
        out=$build/compare/$configuration
        mkdir -p "$out"
        if ! "$oldbuild/$configuration/check" --frames > "$out/old.txt"; then
            echo "$configuration: $rev fails the check driver (see above)"
            exit 1
        fi
        if ! "$build/$configuration/check" --frames > "$out/new.txt"; then
            echo "$configuration: the working tree fails the check driver (see above)"
            exit 1
        fi
        ids=$(awk 'NR == FNR { old[$1] = $2; next } ($1 in old) && old[$1] != $2 { print $1 }' "$out/old.txt" "$out/new.txt")
        count=$(echo "$ids" | grep -c . || true)
        total=$((total + count))
        echo "$configuration: $count frames differ from $rev"
        # Frames one driver draws and the other doesn't, when the drivers differ.
        added=
        for side in new old; do
            if [ $side = new ]; then
                only=$(awk 'NR == FNR { seen[$1]; next } !($1 in seen) { print $1 }' "$out/old.txt" "$out/new.txt")
                added=$only
                who="the working tree"
            else
                only=$(awk 'NR == FNR { seen[$1]; next } !($1 in seen) { print $1 }' "$out/new.txt" "$out/old.txt")
                who=$rev
            fi
            [ -n "$only" ] || continue
            echo "  $(echo "$only" | grep -c .) frames only $who draws, in:"
            echo "$only" | awk -F/ '!seen[$1 "/" $2]++ { print "    " $1 " " $2 }'
        done
        # Up to 3 frames of each changed setting and scene, and of each the working tree adds
        # (in new alone: the page shows them without a before).
        shown=$(echo "$ids" | awk -F/ 'seen[$1 "/" $2]++ < 3')
        shown_added=$(echo "$added" | awk -F/ 'seen[$1 "/" $2]++ < 3')
        total=$((total + $(echo "$shown_added" | grep -c . || true)))
        mkdir -p "$out/old" "$out/new"
        [ -z "$shown" ] || "$oldbuild/$configuration/check" --dump "$out/old" $shown >/dev/null
        [ -z "$shown$shown_added" ] || "$build/$configuration/check" --dump "$out/new" $shown $shown_added >/dev/null
    done
    [ $total -gt 0 ] || exit 0
    python3 -I "$here/compare.py" "$build/compare" $configurations
    rm -rf "$build/compare"/*/old "$build/compare"/*/new
    echo "see $(relative "$build/compare/index.html")"
    echo "$rev's source (to diff against the working tree): $(relative "$old")"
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
