#!/bin/bash
# Checks that the scenes draw what they did: builds the check driver (check.c) in each
# configuration and compares the hashes of its frames, a line per setting and scene, with
# golden/<configuration>.txt. profile and probes have no golden files: they must hash as esp32
# does. The name examples stands for the examples in apps/ (examples.txt), each built with
# examples.c in the esp32 configuration's defines and run for 6 seconds of its clock with keys
# pressed, its frames hashed a line per example and second against golden/examples.txt.
#
#   tools/check/regression.sh [configuration ...]             fails, naming what changed
#   tools/check/regression.sh --update [configuration ...]    rewrites the golden files
#   tools/check/regression.sh --compare [REV] [configuration ...]
#   tools/check/regression.sh --counters [scene ...]          what sr_3d.h counts, per scene
#   tools/check/regression.sh --sanitize [configuration ...]  the check, under ASan and UBSan
#   tools/check/regression.sh --show [configuration] FRAME...  frames as PNGs, to look at
#
# All configurations and examples by default (configurations.txt). After an intended change, --update and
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
# counters summed over them (clip_left to clip_near: the triangles each plane cut). Built by
# tools/build's program (build check) with CC, cc by default, at -O2 without fused multiply-adds,
# so that every compiler draws the same pixels, every configuration's compiles at once.
# --sanitize builds into build/sanitize with AddressSanitizer and UndefinedBehaviorSanitizer,
# stopping at the first error: a stale pointer, an overrun or a leak (where the platform finds
# leaks) fails it even when the pixels come out the same. ubsan.supp lists the undefined
# behaviour known and filed. --show draws the working tree's frames named, in one configuration
# (macos by default), and writes them as PNGs to build/regression/show, listing each with its
# angle and pan: a frame is setting/scene/index (frame/shapes/3), and setting/scene or a scene
# alone (the setting frame) stands for all of its frames; check --frames lists them.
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
# --sanitize, for check_build, or nothing.
variant=

mode=check
rev=
why=
case $1 in
    --update) mode=update; shift ;;
    --sanitize)
        shift
        build=$here/build/sanitize
        variant=--sanitize
        # Recoverable checks, so that the suppressions apply, halting at the first other one.
        export UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1:suppressions=$here/ubsan.supp"
        ;;
    --compare)
        mode=compare
        shift
        if [ $# -gt 0 ] && [ "$1" != examples ] && ! flags_of "$1" >/dev/null 2>&1; then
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
        check_build profile
        # Every scene's lines, or those of the scenes named (the second field).
        "$build/profile/check" --counters | awk -v names=" $* " 'names == "  " || index(names, " " $2 " ")'
        exit "${PIPESTATUS[0]}"
        ;;
    --show)
        shift
        configuration=macos
        if [ $# -gt 0 ] && flags_of "$1" >/dev/null 2>&1; then
            configuration=$1
            shift
        fi
        if [ $# -eq 0 ]; then
            echo "--show needs frames: setting/scene/index, setting/scene or scene" >&2
            exit 2
        fi
        check_build "$configuration"
        check=$build/$configuration/check
        out=$build/show
        rm -rf "$out"
        mkdir -p "$out"
        # A scene, or a setting's scene, stands for each of its frames (the setting frame if none)
        # that isn't panned: one at each angle.
        ids=()
        named=" "
        for name in "$@"; do
            case $name in
                */*/*) ids+=("$name"); named="$named$name " ;;
                *)
                    case $name in */*) ;; *) name=frame/$name ;; esac
                    [ -s "$out/frames.txt" ] || "$check" --frames > "$out/frames.txt"
                    matched=$(awk -v prefix="$name/" 'index($1, prefix) == 1 { print $1 }' "$out/frames.txt")
                    if [ -z "$matched" ]; then
                        echo "--show: no frames of $name (check --frames lists them)" >&2
                        exit 1
                    fi
                    ids+=($matched)
                    ;;
            esac
        done
        "$check" --dump "$out" "${ids[@]}" > "$out/all.txt"
        # The file names have the ids' slashes as dashes; frames without a pose (nuklear) stay.
        awk -v named="$named" -v out="$out/" '{
            id = substr($1, length(out) + 1); sub(/\.ppm:?$/, "", id)
            keep = $0 !~ /pan \(/ || $0 ~ /pan \(0, 0\)/
            for (i = split(named, n, " "); i > 0; --i) { gsub("/", "-", n[i]); keep = keep || n[i] == id }
            if (keep) { print } else { system("rm \"" out id ".ppm\"") }
        }' "$out/all.txt" > "$out/dumped.txt"
        if [ ! -s "$out/dumped.txt" ]; then
            echo "--show: no frame has those ids (check --frames lists them)" >&2
            exit 1
        fi
        python3 "$here/compare.py" --png $(sed 's/:.*//' "$out/dumped.txt")
        sed 's/\.ppm/.png/' "$out/dumped.txt" | while read -r line; do relative "$line"; done
        exit 0
        ;;
    -*) sed -n '2,/^set -e/p' "$0" | sed '$d' | sed 's/^# \{0,1\}//' >&2; exit 2 ;;
esac
# The configurations named, and the examples if examples is among the names.
configurations=
examples=
for name in ${*:-$all_configurations examples}; do
    if [ "$name" = examples ]; then
        examples=$all_examples
    else
        flags_of "$name" >/dev/null
        configurations="$configurations $name"
    fi
done
configurations=${configurations# }
# What the golden files are checked for: the configurations, then examples.
names="$configurations${examples:+ examples}"
names=${names# }

# own_build TREE BUILD CONFIGURATION...: builds the check driver of a revision's TREE (lib, apps,
# platforms, external, tools/check and tools/build) in each configuration into BUILD, with the
# tree's own build program, or its own check.mk in a revision from before that program builds
# the driver.
own_build()
{
    local tree=$1 out=$2 configuration shared
    shift 2
    if [ ! -f "$tree/tools/check/check.mk" ]; then
        # A revision from before each host had its own program prints nothing: it built bin/build.
        local build
        build=$("$tree/tools/build/bootstrap.sh") || return
        "${build:-$tree/tools/build/bin/build}" check --out "$out" "$@"
        return
    fi
    local variables=()
    for configuration in "$@"; do
        variables+=("DEFINES_$configuration=$(flags_of "$configuration")")
    done
    shared=$(sed -e '/^#/d' -e '/^$/d' -e "s|^-I\([^/]\)|-I$tree/\1|" "$tree/platforms/desktop/build_flags.txt" | tr '\n' ' ')
    make -s --no-print-directory -j "$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)" -f "$tree/tools/check/check.mk" \
        REPO="$tree" ROOT="$tree" BUILD="$out" CC="${CC:-cc}" CXX="${CXX:-c++}" SHARED="$shared" \
        CONFIGURATIONS="$*" FLAGS="-O2 -ffp-contract=off -Wall -Wextra -Werror" "${variables[@]}"
}

# run_examples BUILD ROOT MODE OUT: runs each example built in BUILD/examples, from the tree
# ROOT it was built from, with --MODE (hashes or frames), all at once, and writes what they
# print to OUT, in examples.txt's order. An example plays on past a line of its script that it
# can't follow (a widget that isn't there): that is printed, and fails a run for hashes, so that
# --update never writes it into the golden file. One for frames goes on, to compare what it drew.
run_examples()
{
    local dir=$1 root=$2 mode=$3 out=$4 example pids=() status=0
    for example in $examples; do
        (cd "$root" && "$dir/examples/$example/$example" "--$mode") > "$dir/examples/$example/$mode.txt" &
        pids+=($!)
    done
    wait_all "${pids[@]}" || status=1
    for example in $examples; do
        # What is wrong with a script goes to stdout, as whatever an app logs.
        if grep -q '^script: ' "$dir/examples/$example/$mode.txt"; then
            sed -n "s/^script: /$example: &/p" "$dir/examples/$example/$mode.txt" >&2
            [ "$mode" = frames ] || status=1
        fi
    done
    [ $status = 0 ] || return 1
    for example in $examples; do
        cat "$dir/examples/$example/$mode.txt"
    done > "$out"
}

# Only the examples ship resources.
[ -z "$examples" ] || "$here/stray_resources.sh"

# Each command printed on a CI runner (CI set, as Actions does).
[ -z "$CI" ] || set -x
echo "building $names"
check_build $variant $names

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
    # from, built by REV's own build program (own_build). Frames are matched by id, so the two
    # drivers may draw different frames.
    if [ -n "$first" ] && ! check_build --root "$old" --out "$oldbuild" "$first" 2>/dev/null; then
        rm -rf "$old/apps" "$oldbuild"
        ln -s "$repo/apps" "$old/apps"
        if check_build --root "$old" --out "$oldbuild" "$first" 2>/dev/null; then
            echo "$rev's scenes don't build with this driver: comparing its library with today's scenes"
        else
            echo "$rev's library doesn't build with this driver: building $rev's own driver"
            rm -rf "$old" "$oldbuild"
            mkdir -p "$old"
            tools=tools/check
            if git -C "$repo" cat-file -e "$rev:tools/build" 2>/dev/null; then
                tools="$tools tools/build"
            fi
            git -C "$repo" archive "$rev" lib apps platforms external $tools | tar -x -C "$old"
            if ! own_build "$old" "$oldbuild" "$first"; then
                echo "$rev can't be compared: its own driver doesn't build either (see above)."
                echo "--compare HEAD shows what the working tree's changes did."
                exit 1
            fi
        fi
    fi
    if [ -d "$old/tools/check" ]; then
        own_build "$old" "$oldbuild" $configurations
    elif [ -n "$configurations" ]; then
        check_build --root "$old" --out "$oldbuild" $configurations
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
    # The examples: REV's, with this driver (examples.c and today's platform files).
    if [ -n "$examples" ]; then
        out=$build/compare/examples
        mkdir -p "$out/old" "$out/new"
        if ! check_build --root "$old" --out "$oldbuild" examples 2>/dev/null; then
            echo "examples: $rev's examples don't build with examples.c: not compared"
        else
            if ! run_examples "$oldbuild" "$old" frames "$out/old.txt"; then
                echo "examples: $rev's fail (see above)"
                exit 1
            fi
            if ! run_examples "$build" "$repo" frames "$out/new.txt"; then
                echo "examples: the working tree's fail (see above)"
                exit 1
            fi
            ids=$(awk 'NR == FNR { old[$1] = $2; next } ($1 in old) && old[$1] != $2 { print $1 }' "$out/old.txt" "$out/new.txt")
            count=$(echo "$ids" | grep -c . || true)
            total=$((total + count))
            echo "examples: $count frames differ from $rev"
            # Of each example, the first changed frame of each second, 3 at most.
            shown=$(echo "$ids" | awk -F/ '!seen[$1 "/" $2]++' | awk -F/ 'n[$1]++ < 3')
            for example in $examples; do
                frames=$(echo "$shown" | grep "^$example/" || true)
                [ -n "$frames" ] || continue
                (cd "$old" && "$oldbuild/examples/$example/$example" --dump "$out/old" $frames >/dev/null)
                (cd "$repo" && "$build/examples/$example/$example" --dump "$out/new" $frames >/dev/null)
            done
        fi
    fi
    [ $total -gt 0 ] || exit 0
    python3 -I "$here/compare.py" "$build/compare" $names
    rm -rf "$build/compare"/*/old "$build/compare"/*/new
    echo "see $(relative "$build/compare/index.html")"
    echo "$rev's source (to diff against the working tree): $(relative "$old")"
    exit 0
fi

echo "running $names"
for configuration in $configurations; do
    rm -f "$build/$configuration/failed"
    { "$build/$configuration/check" --hashes > "$build/$configuration/hashes.txt" || touch "$build/$configuration/failed"; } &
done
if [ -n "$examples" ]; then
    rm -f "$build/examples/failed"
    { run_examples "$build" "$repo" hashes "$build/examples/hashes.txt" || touch "$build/examples/failed"; } &
fi
wait
failed=0
changed=

# examples' hashes and golden file are named as a configuration's.
for configuration in $names; do
    hashes=$build/$configuration/hashes.txt
    if [ -f "$build/$configuration/failed" ]; then
        echo "$configuration: the check driver failed (see above)"
        failed=1
        continue
    fi
    if [ "$configuration" = profile ] || [ "$configuration" = probes ]; then
        expected=$build/esp32/hashes.txt
        [ -f "$expected" ] || expected=$here/golden/esp32.txt
        if ! diff -q "$expected" "$hashes" >/dev/null; then
            echo "$configuration: draws differently from esp32:"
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
        if [ "$configuration" = examples ]; then
            echo "examples: changed (example, second):"
        else
            echo "$configuration: changed (setting, scene):"
        fi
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
