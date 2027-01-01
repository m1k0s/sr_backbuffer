#!/bin/bash
# The quick check before a commit on a task's branch: builds and checks what the branch changes
# since it left master (committed, uncommitted and untracked), nothing else, at the same time,
# with a line for each step as it ends:
#
#   tools/precommit.sh
#
#   desktop     each app whose folder changed, in debug (build.sh on macOS or Linux); the test
#               app in debug when lib/, platforms/, apps/content/, apps/shared/ or external/ changed
#   regression  regression.sh macos esp32 examples, when lib/, apps/, platforms/common/,
#               platforms/desktop/, platforms/posix/, external/ or tools/check/ changed
#   esp32       codegen.py --build (the timed env's build, and its pixel loops against
#               codegen.txt) when lib/, apps/demo/, apps/content/, apps/shared/, platforms/esp32/ or
#               platformio.ini changed; each other app whose folder changed, on that env
#               (when PlatformIO is installed); then package.py --esp32, when examples/,
#               platforms/esp32/lib/, library.json, package.py or a script of the package's changed
#   package     package.py (the PlatformIO package, in projects for this machine) when lib/,
#               apps/content/fonts/, apps/shared/ or CMakeLists.txt changed and the esp32 step doesn't
#               run it (when PlatformIO is installed)
#   arduino     arduino.sh (no Arduino API in the sources) when lib/, apps/ or platforms/
#               changed
#   standalone  standalone.sh (the headers alone, as C99 and C++20) when lib/ or tools/check/ changed
#   assets      check_m3g.py (m3g_to_header.py's blending and sprites) when tools/assets/ changed
#   packs       check_make_pack.py (make_pack.py's prefabs and scenes) when tools/assets/,
#               lib/sr_assets/ or lib/sr_3d_scene/ changed
#   bindings    make_bindings.py --check (that the Unity package's C# is made from the headers as
#               they are, comments included) when a library's header or that C# changed (on a Mac)
#   docs        doxygen2md.py (the API wiki's pages, which fail on Doxygen's warnings) when a
#               header it reads, its settings or a guide in docs/ changed, or a file is gone, as
#               a guide may link to it (when Doxygen is installed)
#   workflows   check_workflows.py (each expression where GitHub allows it, as Gitea doesn't
#               check) when .github/ changed
#   ci_inputs   ci_inputs.py --check (that CI runs nothing it is said never to read) when
#               .github/, tools/ or a platform's scripts changed
#
# A change to comments, notes or tools that CI doesn't read (tools/ci_inputs.py) may land after this
# alone: desktop, arduino, bindings and docs are the checks that read comments.
#
# First it refuses a new file over 1 MB, such as a tool's output left in the worktree, which
# `git add -A` would commit; SR_LARGE_FILES=1 lets one through. It also refuses files in an app's
# resources/ that git doesn't track (tools/check/stray_resources.sh).
#
# It is not the gate for master: tools/ci.py is, before tools/land.py, and catches what this
# skips (release builds, other compilers, every configuration and env). Each step's output goes
# to build/precommit/<step>.log; a failed step's last lines are printed at the end, and the exit
# status is 1 if any failed. On Windows, tools\verify.bat.
set -e
repo=$(cd "$(dirname "$0")/.." && pwd)
logs=$repo/build/precommit
[ $# = 0 ] || { sed -n '2,/^set -e/p' "$0" | sed '$d' | sed 's/^# \{0,1\}//' >&2; exit 2; }
pio=$(command -v pio || true)
[ -n "$pio" ] || [ ! -x ~/.platformio/penv/bin/pio ] || pio=~/.platformio/penv/bin/pio
case $(uname) in
    Darwin) build=platforms/macos/build.sh ;;
    Linux) build=platforms/linux/build.sh ;;
    *) echo "precommit.sh: macOS or Linux (tools\\verify.bat on Windows)" >&2; exit 2 ;;
esac

cd "$repo"
base=$(git merge-base master HEAD)
changed=$( (git diff --name-only "$base"; git ls-files --others --exclude-standard) | sort -u)
large=$( (git -c core.quotePath=false diff --name-only --diff-filter=A "$base"
          git -c core.quotePath=false ls-files --others --exclude-standard) | sort -u |
    while IFS= read -r file; do
        [ ! -f "$file" ] || [ "$(wc -c < "$file")" -le 1000000 ] || echo "  $file"
    done)
if [ -n "$large" ] && [ -z "$SR_LARGE_FILES" ]; then
    printf 'precommit.sh: new files over 1 MB (SR_LARGE_FILES=1 if they belong here):\n%s\n' "$large" >&2
    exit 1
fi
tools/check/stray_resources.sh
touches()
{
    echo "$changed" | grep -q -E "$1"
}

# The apps to build: those whose own folder changed, and the test app when shared code did.
apps=
for app in $(echo "$changed" | sed -n 's#^apps/\([^/]*\)/.*#\1#p' | sort -u); do
    [ "$app" = content ] || [ "$app" = shared ] || [ ! -d "apps/$app" ] || apps="$apps $app"
done
if touches '^(lib|platforms|apps/content|apps/shared|external)/'; then
    case " $apps " in *" demo "*) ;; *) apps="demo$apps" ;; esac
fi
others=$(echo $apps | tr ' ' '\n' | grep -v -x demo || true)

rm -rf "$logs"
mkdir -p "$logs"

# step NAME COMMAND...: runs COMMAND in the background, logging to NAME's log, and prints
# NAME's result when it ends.
pids=
steps=
step()
{
    local name=$1
    shift
    steps="$steps $name"
    (
        start=$SECONDS
        if "$@" > "$logs/$name.log" 2>&1; then
            echo "  ok      $name ($((SECONDS - start)) s)"
        else
            touch "$logs/$name.failed"
            echo "  FAILED  $name ($((SECONDS - start)) s): build/precommit/$name.log"
        fi
    ) &
    pids="$pids $!"
}

desktop()
{
    for app in $apps; do
        "$build" debug "$app" || return 1
    done
}

# What package.py builds for the ESP32.
package_esp32='^(examples|platforms/esp32/lib)/|^library\.json$|^platforms/esp32/(package_resources|resources_image)\.py$|^tools/(check/package|pack_resources)\.py$'

# One build after another: a build edits a file in the framework's package. codegen.py --build
# first, as it reads the test app's build.
esp32()
{
    if touches '^(lib|apps/demo|apps/content|apps/shared|platforms/esp32)/|^platformio\.ini$'; then
        python3 -I tools/check/codegen.py --build || return 1
    fi
    for app in $others; do
        SR_APP=$app tools/pio_lock.py "$pio" run -e T-Display-S3-AMOLED-touch || return 1
    done
    if touches "$package_esp32"; then
        python3 -I tools/check/package.py --esp32 || return 1
    fi
}

[ -z "$apps" ] || step desktop desktop
if touches '^(lib|apps|platforms)/'; then
    step arduino tools/check/arduino.sh
fi
if touches '^(lib|tools/check)/'; then
    step standalone tools/check/standalone.sh
fi
if touches '^tools/assets/'; then
    step assets python3 -I tools/assets/check_m3g.py
fi
if touches '^(tools/assets|lib/sr_assets|lib/sr_3d_scene)/'; then
    step packs python3 -I tools/assets/check_make_pack.py
fi
if [ "$(uname)" = Darwin ] && touches '^lib/(backbuffer|sr_3d|sr_3d_scene|sr_assets)/.*\.h$|^unity_exporter/(native/|package/Runtime/|package/package\.json)'; then
    step bindings unity_exporter/native/make_bindings.py --check
fi
if touches '^(\.github|tools/ci/check_workflows\.py)'; then
    step workflows python3 -I tools/ci/check_workflows.py
fi
gone=$(git diff --no-renames --diff-filter=D --name-only "$base")
if [ -n "$gone" ] || touches '^(lib|platforms/(common|esp32/lib/sr_esp32(_board)?))/.*\.(h|dox)$|^docs/.*\.md$|^LICENSE$|^tools/docs/doxygen2md\.py$'; then
    if command -v doxygen > /dev/null; then
        step docs python3 -I tools/docs/doxygen2md.py build/precommit/wiki
    else
        echo "  skipped docs (no Doxygen)"
    fi
fi
if touches '^(\.github|tools|platforms)/|^platformio\.ini$'; then
    step ci_inputs python3 -I tools/ci_inputs.py --check
fi
if touches '^(lib|apps|platforms/(common|desktop|posix)|external|tools/check)/'; then
    step regression tools/check/regression.sh macos esp32 examples
fi
if [ -n "$pio" ] && ! touches "$package_esp32" && touches '^(lib|apps/content/fonts|apps/shared)/|^CMakeLists\.txt$'; then
    step package python3 -I tools/check/package.py
fi
if touches '^(lib|apps|platforms/esp32)/|^platformio\.ini$' || touches "$package_esp32"; then
    if [ -n "$pio" ]; then
        step esp32 esp32
    else
        echo "  skipped esp32 (no PlatformIO)"
    fi
fi
if [ -z "$steps" ]; then
    echo "nothing to build or check in what changed since master"
    exit 0
fi
echo "running$steps${apps:+ (apps:$apps)}"
for pid in $pids; do
    wait "$pid" || true
done

failed=0
for name in $steps; do
    if [ -f "$logs/$name.failed" ]; then
        echo
        echo "== $name: the end of build/precommit/$name.log"
        tail -n 20 "$logs/$name.log"
        failed=1
    fi
done
[ $failed = 0 ] && echo "all passed" || echo "failed"
exit $failed
