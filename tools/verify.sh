#!/bin/bash
# Everything a commit has to pass, at the same time, with a line for each step as it ends:
#
#   tools/verify.sh            this machine: the regression tests (every configuration), the
#                              apps in debug and release (Xcode on macOS, build.sh on Linux),
#                              every ESP32 env, codegen.py and the hello apps on one env
#                              (when PlatformIO is installed)
#   tools/verify.sh --remote   and Linux on debian, and Windows (clang-cl and cl) in its VM
#
# On Windows, tools\verify.bat does the same on that machine.
#
# Each step's output goes to build/verify/<step>.log; a failed step's last lines are printed at
# the end, and the exit status is 1 if any failed. --remote copies the working tree into folders
# of this checkout's own, replacing what an earlier run left: ~/verify/<checkout> on debian,
# ~/vm/verify/<checkout> (the VM's Z:\verify\<checkout>), and in the VM C:\verify\<checkout>
# and C:\build\verify-<checkout>-<compiler>. VERIFY_LINUX and VERIFY_WINDOWS name the machines
# (debian.local, and $USER@192.168.122.60 reached through it).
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
            platforms/macos/build.sh debug hello_2d_world && platforms/macos/build.sh release hello_2d_world &&
            platforms/macos/build.sh debug hello_3d_world && platforms/macos/build.sh release hello_3d_world && platforms/macos/build.sh debug hello_platform && platforms/macos/build.sh release hello_platform &&
            platforms/macos/build.sh debug orbit_camera && platforms/macos/build.sh release orbit_camera && platforms/macos/build.sh debug animation_viewer && platforms/macos/build.sh release animation_viewer && platforms/macos/build.sh debug animated_crate && platforms/macos/build.sh release animated_crate && platforms/macos/build.sh debug alien_march && platforms/macos/build.sh release alien_march && platforms/macos/build.sh debug alien_march_3d && platforms/macos/build.sh release alien_march_3d && platforms/macos/build.sh debug ruin_dash && platforms/macos/build.sh release ruin_dash ;;
        Linux) platforms/linux/build.sh debug && platforms/linux/build.sh release &&
            platforms/linux/build.sh debug hello_2d_world && platforms/linux/build.sh release hello_2d_world &&
            platforms/linux/build.sh debug hello_3d_world && platforms/linux/build.sh release hello_3d_world && platforms/linux/build.sh debug hello_platform && platforms/linux/build.sh release hello_platform &&
            platforms/linux/build.sh debug orbit_camera && platforms/linux/build.sh release orbit_camera && platforms/linux/build.sh debug animation_viewer && platforms/linux/build.sh release animation_viewer && platforms/linux/build.sh debug animated_crate && platforms/linux/build.sh release animated_crate && platforms/linux/build.sh debug alien_march && platforms/linux/build.sh release alien_march && platforms/linux/build.sh debug alien_march_3d && platforms/linux/build.sh release alien_march_3d && platforms/linux/build.sh debug ruin_dash && platforms/linux/build.sh release ruin_dash ;;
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
        SR_APP=alien_march "$pio" run -e T-Display-S3-AMOLED-touch &&
        SR_APP=alien_march_3d "$pio" run -e T-Display-S3-AMOLED-touch &&
        SR_APP=ruin_dash "$pio" run -e T-Display-S3-AMOLED-touch
}

on_linux()
{
    ssh -o BatchMode=yes "$linux" "cd verify/$checkout && platforms/linux/build.sh debug && platforms/linux/build.sh release && platforms/linux/build.sh debug hello_2d_world && platforms/linux/build.sh release hello_2d_world && platforms/linux/build.sh debug hello_3d_world && platforms/linux/build.sh release hello_3d_world && platforms/linux/build.sh debug hello_platform && platforms/linux/build.sh release hello_platform && platforms/linux/build.sh debug orbit_camera && platforms/linux/build.sh release orbit_camera && platforms/linux/build.sh debug animation_viewer && platforms/linux/build.sh release animation_viewer && platforms/linux/build.sh debug animated_crate && platforms/linux/build.sh release animated_crate && platforms/linux/build.sh debug alien_march && platforms/linux/build.sh release alien_march && platforms/linux/build.sh debug alien_march_3d && platforms/linux/build.sh release alien_march_3d && platforms/linux/build.sh debug ruin_dash && platforms/linux/build.sh release ruin_dash && tools/check/regression.sh"
}

# on_windows COMPILER
on_windows()
{
    ssh -o BatchMode=yes -J "$linux" "$windows" "cmd /c \"set CC=$1&& set BUILD_DIR=C:\\build\\verify-$checkout-$1&& cd /d C:\\verify\\$checkout&& platforms\\windows\\build.bat debug&& platforms\\windows\\build.bat release&& platforms\\windows\\build.bat debug hello_2d_world&& platforms\\windows\\build.bat release hello_2d_world&& platforms\\windows\\build.bat debug hello_3d_world&& platforms\\windows\\build.bat release hello_3d_world&& platforms\\windows\\build.bat debug hello_platform&& platforms\\windows\\build.bat release hello_platform&& platforms\\windows\\build.bat debug orbit_camera&& platforms\\windows\\build.bat release orbit_camera&& platforms\\windows\\build.bat debug animation_viewer&& platforms\\windows\\build.bat release animation_viewer&& platforms\\windows\\build.bat debug animated_crate&& platforms\\windows\\build.bat release animated_crate&& platforms\\windows\\build.bat debug alien_march&& platforms\\windows\\build.bat release alien_march&& platforms\\windows\\build.bat debug alien_march_3d&& platforms\\windows\\build.bat release alien_march_3d&& platforms\\windows\\build.bat debug ruin_dash&& platforms\\windows\\build.bat release ruin_dash&& tools\\check\\regression.bat\""
}

if $remote; then
    echo "copying the working tree to $linux"
    for folder in "verify/$checkout" "vm/verify/$checkout"; do
        ssh -o BatchMode=yes "$linux" "mkdir -p $folder"
        rsync -a --delete --exclude=.git --exclude=.pio --exclude=build/ --exclude=docs/ ./ "$linux:$folder/"
    done
    # The VM builds from a copy on its own disk, C:, which reads faster than Z: (its share).
    ssh -o BatchMode=yes -J "$linux" "$windows" "robocopy Z:\\verify\\$checkout C:\\verify\\$checkout /MIR /XD build .pio /NFL /NDL /NJH /NJS /NP; if (\$LASTEXITCODE -ge 8) { exit 1 } else { exit 0 }" > /dev/null
fi

steps="regression app"
step regression tools/check/regression.sh
step app app
if [ -n "$pio" ]; then
    step esp32 esp32
    steps="$steps esp32"
else
    echo "  skipped esp32 (no PlatformIO)"
fi
if $remote; then
    step linux on_linux
    step windows-clang-cl on_windows clang-cl
    step windows-cl on_windows cl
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
exit $failed
