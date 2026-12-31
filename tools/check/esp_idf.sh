#!/bin/bash
# Checks the ESP-IDF component (CMakeLists.txt, idf_component.yml and Kconfig at the root) as a
# project gets it, in the project esp_idf/ here (macOS, Linux):
#
#   tools/check/esp_idf.sh [IMAGE]
#
# It runs in ESP-IDF's Docker image, espressif/idf:v5.5.5 unless IMAGE names another: 5 GB to
# download, once, then three minutes the first time and 25 seconds after that. DOCKER_HOST can name
# another machine's Docker (ssh://HOST), as nothing here is mounted. Where idf.py is on PATH, as
# after ESP-IDF's export.sh, it needs no Docker.
#
# It checks that:
#   - idf_component.yml's version is SR_BACKBUFFER_VERSION
#   - the component manager's package, which holds the files that idf_component.yml names, is all
#     that a project needs: one that uses the libraries and a font builds without warnings, for the
#     ESP32-S3 in both pixel formats and for the ESP32-C3
#   - the package's example, examples/esp_lcd_panel, builds without warnings for the same three. The
#     emulator has no panel: tools/board.py --esp-idf runs it on a board
#   - the project draws the same pixels as a computer does (standalone.c), in ESP-IDF's emulator, so
#     the format that menuconfig chose reached both the library and the program
#
# v5.5.5 is the ESP-IDF of the Arduino core that platformio.ini pins: change them together.
set -e
image=${1:-espressif/idf:v5.5.5}
case $1 in
    -*) sed -n '2,/^set -e/p' "$0" | sed '$d' | sed 's/^# \{0,1\}//' >&2; exit 2 ;;
esac
cd "$(dirname "$0")/../.."

if ! command -v idf.py > /dev/null; then
    command -v docker > /dev/null || { echo "esp_idf.sh: neither idf.py nor Docker here" >&2; exit 1; }
    # The working tree goes in through a pipe, not a mount: in the local CI this runs in a container
    # itself, whose files Docker can't mount. The volume keeps ccache's objects between runs.
    git ls-files -z --cached --others --exclude-standard |
        while IFS= read -r -d '' file; do [ ! -f "$file" ] || printf '%s\0' "$file"; done |
        tar -c --null -T - |
        docker run --rm -i -v sr-ccache-esp-idf:/ccache -e CCACHE_DIR=/ccache "$image" \
            bash -c 'mkdir /sr_backbuffer && cd /sr_backbuffer && tar -x && tools/check/esp_idf.sh'
    exit
fi

out=$PWD/tools/check/build/esp_idf
rm -rf "$out"
mkdir -p "$out"

# run LOG COMMAND...: runs COMMAND, and if it fails prints the errors in its output, or its end.
run()
{
    local log=$out/$1.log
    shift
    "$@" > "$log" 2>&1 < /dev/null && return
    grep -E -A 5 'error:|CMake Error|undefined reference' "$log" | head -n 60 || true
    tail -n 15 "$log"
    echo "esp_idf.sh: failed: $*"
    return 1
}

version=$(awk '$2 ~ /^SR_BACKBUFFER_VERSION_(MAJOR|MINOR|PATCH)$/ { printf "%s%s", dot, $3; dot = "." }' lib/backbuffer/sr_backbuffer.h)
grep -q "^version: \"$version\"\$" idf_component.yml || { echo "esp_idf.sh: idf_component.yml's version isn't SR_BACKBUFFER_VERSION, $version" >&2; exit 1; }

# The package, unpacked where esp_idf/main/idf_component.yml says it is.
run pack compote component pack --name sr_backbuffer --dest-dir "$out"
mkdir "$out/sr_backbuffer"
tar -xf "$out/sr_backbuffer_$version.tgz" -C "$out/sr_backbuffer"

# build NAME PROJECT TARGET FORMAT: builds a project for a chip in a pixel format, without warnings.
build()
{
    local defaults=sdkconfig.defaults
    [ "$4" = RGB565_SWAPPED ] || defaults="$defaults;$PWD/tools/check/esp_idf/sdkconfig.rgb565"
    run "$1-build" idf.py -C "$2" -D IDF_TARGET="$3" -D SDKCONFIG_DEFAULTS="$defaults" build || return 1
    if grep -q 'warning:' "$out/$1-build.log"; then
        grep -A 5 'warning:' "$out/$1-build.log"
        echo "esp_idf.sh: $1 builds with warnings"
        return 1
    fi
}

# example TARGET FORMAT: builds the package's example, in a copy of the package, whose folder needs
# the component's name.
example()
{
    local name=esp_lcd_panel-$1-$2
    mkdir "$out/$name"
    cp -R "$out/sr_backbuffer" "$out/$name"
    build "$name" "$out/$name/sr_backbuffer/examples/esp_lcd_panel" "$1" "$2" || return 1
    echo "  ok      $name"
}

# check TARGET FORMAT: builds the project, runs it and compares what it draws with a computer's
# pixels in the same format.
check()
{
    local name=$1-$2 expected found
    cp -R tools/check/esp_idf "$out/$name"
    cp tools/check/standalone.c "$out/$name/main"
    build "$name" "$out/$name" "$1" "$2" || return 1

    gcc -w -DSR_PIXEL_"$2" -Ilib/backbuffer -Ilib/sr_3d -Ilib/sr_3d_scene -Ilib/sr_assets \
        tools/check/standalone.c tools/check/standalone_libraries.c -o "$out/$name-computer" || return 1
    expected=$("$out/$name-computer") || return 1
    run "$name-run" timeout 120 idf.py -C "$out/$name" qemu --qemu-extra-args=-no-reboot || return 1
    found=$(tr -d '\r' < "$out/$name-run.log" | grep -E '^([0-9a-f]{8}|text: [1-9][0-9]* pixels|standalone: 0)$' | tr '\n' ' ')
    case $found in
        "text: "*" pixels $expected standalone: 0 ") echo "  ok      $name: $found" ;;
        *) tail -n 40 "$out/$name-run.log"; echo "esp_idf.sh: $name printed \"$found\", not a text and $expected"; return 1 ;;
    esac
}

# At the same time, as much of a build runs on one core.
pids=
for step in check example; do
    $step esp32s3 RGB565_SWAPPED & pids="$pids $!"
    $step esp32s3 RGB565 & pids="$pids $!"
    $step esp32c3 RGB565_SWAPPED & pids="$pids $!"
done
failed=0
for pid in $pids; do
    wait "$pid" || failed=1
done
[ $failed = 0 ] || { echo "esp_idf.sh: failed" >&2; exit 1; }
echo "esp_idf.sh: the component and its example build, and it draws as it should"
