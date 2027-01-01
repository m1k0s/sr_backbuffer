#!/bin/bash
# What tools/ci.py runs (build.yml), on this machine and, with --remote, on debian and the
# Windows VM: the gate before tools/land.py when the local CI is down. At the same time, with a
# line for each step as it ends:
#
#   tools/verify.sh            this machine: arduino.sh, standalone.sh, check_m3g.py and
#                              check_make_pack.py, the regression tests (every
#                              configuration), the test app in debug and release and the other
#                              apps in release (build.sh on macOS and Linux),
#                              the Unity package's libraries,
#                              every ESP32 env, codegen.py, the other apps on one env and the
#                              PlatformIO package (tools/check/package.py --esp32; when
#                              PlatformIO is installed), the ESP-IDF component
#                              (tools/check/esp_idf.sh, when ESP-IDF is on PATH or Docker is
#                              running), and the API wiki's pages (tools/docs/doxygen2md.py, when
#                              Doxygen is installed)
#   tools/verify.sh --remote   and Linux on debian, and Windows (clang-cl and cl) in its VM; the
#                              ESP-IDF component with debian's Docker
#
# On Windows, tools\verify.bat does the same on that machine.
#
# Each step's output goes to build/verify/<step>.log; a failed step's last lines are printed at
# the end, and the exit status is 1 if any failed. --remote copies the working tree into folders
# of this checkout's own, replacing what an earlier run left: ~/verify/<checkout> on debian,
# ~/vm/verify/<checkout> (the VM's Z:\verify\<checkout>), and in the VM C:\verify\<checkout>
# and C:\build\verify-<checkout>-<compiler>. VERIFY_LINUX and VERIFY_WINDOWS name the machines
# (debian.local, and $USER@192.168.122.60 reached through it). A --remote run that passes records
# the working tree's git tree in ci_passed.txt, as tools/ci.py does, for tools/land.py
# (tools/ci_inputs.py).
set -e
repo=$(cd "$(dirname "$0")/.." && pwd)
logs=$repo/build/verify
checkout=$(basename "$repo")
linux=${VERIFY_LINUX:-debian.local}
windows=${VERIFY_WINDOWS:-$USER@192.168.122.60}
remote=false
case $1 in
    --remote) remote=true ;;
    "") ;;
    *) sed -n '2,/^set -e/p' "$0" | sed '$d' | sed 's/^# \{0,1\}//' >&2; exit 2 ;;
esac
pio=$(command -v pio || true)
[ -n "$pio" ] || [ ! -x ~/.platformio/penv/bin/pio ] || pio=~/.platformio/penv/bin/pio

rm -rf "$logs"
mkdir -p "$logs"
cd "$repo"

# The working tree as a git tree, untracked files too, staged through an index of its own.
GIT_INDEX_FILE=$logs/index git read-tree HEAD
GIT_INDEX_FILE=$logs/index git add -A
tree=$(GIT_INDEX_FILE=$logs/index git write-tree)
rm -f "$logs/index"

# step NAME COMMAND...: runs COMMAND in the background, logging to NAME's log, and prints
# NAME's result when it ends.
pids=
step()
{
    local name=$1
    shift
    (
        start=$SECONDS
        if "$@" > "$logs/$name.log" 2>&1; then
            echo "  ok      $name ($((SECONDS - start)) s)"
        else
            touch "$logs/$name.failed"
            echo "  FAILED  $name ($((SECONDS - start)) s): build/verify/$name.log"
        fi
    ) &
    pids="$pids $!"
}

app()
{
    case $(uname) in
        Darwin) platforms/macos/build.sh debug && platforms/macos/build.sh release &&
            platforms/macos/build.sh release hello_2d_world &&
            platforms/macos/build.sh release hello_3d_world && platforms/macos/build.sh release hello_platform &&
            platforms/macos/build.sh release orbit_camera && platforms/macos/build.sh release animation_viewer && platforms/macos/build.sh release animated_crate && platforms/macos/build.sh release particle_fountain && platforms/macos/build.sh release alien_march && platforms/macos/build.sh release alien_march_3d && platforms/macos/build.sh release ruin_dash --trace && platforms/macos/build.sh release ruin_dash && platforms/macos/build.sh release procedural_worlds && platforms/macos/build.sh release scene_raid && platforms/macos/build.sh release pack_viewer && platforms/macos/build.sh release power_test &&
            unity_exporter/native/make_bindings.py --check && unity_exporter/native/package.sh ;;
        Linux) platforms/linux/build.sh debug && platforms/linux/build.sh release &&
            platforms/linux/build.sh release hello_2d_world &&
            platforms/linux/build.sh release hello_3d_world && platforms/linux/build.sh release hello_platform &&
            platforms/linux/build.sh release orbit_camera && platforms/linux/build.sh release animation_viewer && platforms/linux/build.sh release animated_crate && platforms/linux/build.sh release particle_fountain && platforms/linux/build.sh release alien_march && platforms/linux/build.sh release alien_march_3d && platforms/linux/build.sh release ruin_dash --trace && platforms/linux/build.sh release ruin_dash && platforms/linux/build.sh release procedural_worlds && platforms/linux/build.sh release scene_raid && platforms/linux/build.sh release pack_viewer && platforms/linux/build.sh release power_test && unity_exporter/native/build.sh ;;
    esac
}

# Every env, one after another: a build edits a file in the framework's package, so two at once
# on one machine can fail each other. The other apps after codegen.py, which reads the demo's.
esp32()
{
    "$pio" run && python3 -I tools/check/codegen.py &&
        SR_APP=hello_2d_world "$pio" run -e T-Display-S3-AMOLED-touch &&
        SR_APP=hello_3d_world "$pio" run -e T-Display-S3-AMOLED-touch &&
        SR_APP=hello_platform "$pio" run -e T-Display-S3-AMOLED-touch &&
        SR_APP=orbit_camera "$pio" run -e T-Display-S3-AMOLED-touch &&
        SR_APP=animation_viewer "$pio" run -e T-Display-S3-AMOLED-touch &&
        SR_APP=animated_crate "$pio" run -e T-Display-S3-AMOLED-touch &&
        SR_APP=particle_fountain "$pio" run -e T-Display-S3-AMOLED-touch &&
        SR_APP=alien_march "$pio" run -e T-Display-S3-AMOLED-touch &&
        SR_APP=alien_march_3d "$pio" run -e T-Display-S3-AMOLED-touch &&
        SR_APP=ruin_dash "$pio" run -e T-Display-S3-AMOLED-touch &&
        SR_APP=procedural_worlds "$pio" run -e T-Display-S3-AMOLED-touch &&
        SR_APP=scene_raid "$pio" run -e T-Display-S3-AMOLED-touch &&
        SR_APP=power_test "$pio" run -e T-Display-S3-AMOLED-touch &&
        python3 -I tools/check/package.py --esp32
}

on_linux()
{
    ssh -o BatchMode=yes "$linux" "cd verify/$checkout && platforms/linux/build.sh debug && platforms/linux/build.sh release && platforms/linux/build.sh release hello_2d_world && platforms/linux/build.sh release hello_3d_world && platforms/linux/build.sh release hello_platform && platforms/linux/build.sh release orbit_camera && platforms/linux/build.sh release animation_viewer && platforms/linux/build.sh release animated_crate && platforms/linux/build.sh release particle_fountain && platforms/linux/build.sh release alien_march && platforms/linux/build.sh release alien_march_3d && platforms/linux/build.sh release ruin_dash --trace && platforms/linux/build.sh release ruin_dash && platforms/linux/build.sh release procedural_worlds && platforms/linux/build.sh release scene_raid && platforms/linux/build.sh release pack_viewer && platforms/linux/build.sh release power_test && unity_exporter/native/make_bindings.py --check && unity_exporter/native/build.sh && tools/check/standalone.sh clang gcc && tools/check/regression.sh"
}

# on_windows COMPILER CONFIGURATION: the test app in debug and release, the other apps in
# CONFIGURATION, as build.yml builds them with COMPILER, and the Unity package's libraries with clang-cl.
on_windows()
{
    local unity=
    if [ "$1" = clang-cl ]; then unity="unity_exporter\\native\\build.bat&& "; fi
    ssh -o BatchMode=yes -J "$linux" "$windows" "cmd /c \"set CC=$1&& set BUILD_DIR=C:\\build\\verify-$checkout-$1&& cd /d C:\\verify\\$checkout&& platforms\\windows\\build.bat debug&& platforms\\windows\\build.bat release&& platforms\\windows\\build.bat $2 hello_2d_world&& platforms\\windows\\build.bat $2 hello_3d_world&& platforms\\windows\\build.bat $2 hello_platform&& platforms\\windows\\build.bat $2 orbit_camera&& platforms\\windows\\build.bat $2 animation_viewer&& platforms\\windows\\build.bat $2 animated_crate&& platforms\\windows\\build.bat $2 alien_march&& platforms\\windows\\build.bat $2 alien_march_3d&& platforms\\windows\\build.bat $2 ruin_dash&& platforms\\windows\\build.bat $2 procedural_worlds&& platforms\\windows\\build.bat $2 scene_raid&& platforms\\windows\\build.bat $2 pack_viewer&& platforms\\windows\\build.bat $2 power_test&& ${unity}tools\\check\\regression.bat\""
}

if $remote; then
    echo "copying the working tree to $linux"
    for folder in "verify/$checkout" "vm/verify/$checkout"; do
        ssh -o BatchMode=yes "$linux" "mkdir -p $folder"
        # Every build/ folder but tools/build, the build program, and not its bin/, so --delete
        # keeps the programs compiled there.
        rsync -a --delete --exclude=.git --exclude=.pio --exclude=/tools/build/bin/ \
            --include=/tools/build/ --exclude=build/ --exclude=docs/ ./ "$linux:$folder/"
    done
    # The VM builds from a copy on its own disk, C:, which reads faster than Z: (its share). The
    # copy above has no build/ folders but tools/build; the VM's own build program, in its bin/,
    # stays.
    ssh -o BatchMode=yes -J "$linux" "$windows" "robocopy Z:\\verify\\$checkout C:\\verify\\$checkout /MIR /XD .pio C:\\verify\\$checkout\\tools\\build\\bin /NFL /NDL /NJH /NJS /NP; if (\$LASTEXITCODE -ge 8) { exit 1 } else { exit 0 }" > /dev/null
fi

steps="arduino standalone assets regression app"
assets()
{
    python3 -I tools/assets/check_m3g.py && python3 -I tools/assets/check_make_pack.py
}
step arduino tools/check/arduino.sh
step standalone tools/check/standalone.sh
step assets assets
step regression tools/check/regression.sh
step app app
if [ -n "$pio" ]; then
    step esp32 esp32
    steps="$steps esp32"
else
    echo "  skipped esp32 (no PlatformIO)"
fi
if $remote; then
    step esp_idf env DOCKER_HOST="ssh://$linux" tools/check/esp_idf.sh
    steps="$steps esp_idf"
elif command -v idf.py > /dev/null || docker info > /dev/null 2>&1; then
    step esp_idf tools/check/esp_idf.sh
    steps="$steps esp_idf"
else
    echo "  skipped esp_idf (no ESP-IDF, nor Docker running)"
fi
if command -v doxygen > /dev/null; then
    step docs python3 -I tools/docs/doxygen2md.py build/wiki
    steps="$steps docs"
else
    echo "  skipped docs (no Doxygen)"
fi
if $remote; then
    step linux on_linux
    step windows-clang-cl on_windows clang-cl release
    step windows-cl on_windows cl debug
    steps="$steps linux windows-clang-cl windows-cl"
fi
echo "running $steps"
for pid in $pids; do
    wait "$pid" || true
done

failed=0
for name in $steps; do
    if [ -f "$logs/$name.failed" ]; then
        echo
        echo "== $name: the end of build/verify/$name.log"
        tail -n 20 "$logs/$name.log"
        failed=1
    fi
done
[ $failed = 0 ] && echo "all passed" || echo "failed"
if [ $failed = 0 ] && $remote; then
    python3 -I tools/ci_inputs.py --record "$tree" verify.sh "$checkout"
fi
exit $failed
