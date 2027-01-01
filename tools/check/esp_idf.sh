#!/bin/bash
# Checks the ESP-IDF component (CMakeLists.txt, idf_component.yml and Kconfig at the root) as a
# project gets it, in the project esp_idf/ here (macOS, Linux):
#
#   tools/check/esp_idf.sh [IMAGE]
#
# It runs in ESP-IDF's Docker image, espressif/idf:v5.5.5 unless IMAGE names another: 5 GB to
# download, once, then three minutes the first time and 40 seconds after that. DOCKER_HOST can name
# another machine's Docker (ssh://HOST), as nothing here is mounted. Where idf.py is on PATH, as
# after ESP-IDF's export.sh, it needs no Docker.
#
# It checks that:
#   - idf_component.yml's version is SR_BACKBUFFER_VERSION
#   - the component manager's package, which holds the files that idf_component.yml names, is all
#     that a project needs: one that uses the libraries and a font builds without warnings, for the
#     ESP32-S3 in both pixel formats and for the ESP32-C3
#   - the package's examples build without warnings: examples/esp_lcd_panel for the same three,
#     examples/board_touch for its two boards and examples/resources. The emulator has none of
#     their panels: tools/board.py --esp-idf runs them on a board
#   - a program links the drivers of the board that it names (sr_esp32_board.h) and no others. The
#     first example names none, so it has none of them, nor ESP-IDF's I2C and ADC drivers, which
#     check at start-up that the program doesn't use the older ones. The serial port's are linked only
#     if the program starts it, as esp_idf/main/board.c does, and the examples don't: nor do they have
#     ESP-IDF's ring buffer, whose code is in internal RAM
#   - the project draws the same pixels as a computer does (standalone.c), in ESP-IDF's emulator, so
#     the format that menuconfig chose reached both the library and the program
#   - there, the resource pack that sr_backbuffer_create_resources_image() (project_include.cmake)
#     flashed is read, and damaged ones are refused (esp_idf/main/resources.c)
#   - a changed file is in the next build's pack, and a build fails where that function says so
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
    # A Mac's tar adds each file's extended attributes twice: COPYFILE_DISABLE stops the ._ file
    # beside it, --no-xattrs the header that Linux's tar warns about.
    git ls-files -z --cached --others --exclude-standard |
        while IFS= read -r -d '' file; do [ ! -f "$file" ] || printf '%s\0' "$file"; done |
        COPYFILE_DISABLE=1 tar --no-xattrs -c --null -T - |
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

# The files that the project packs, which esp_idf/main/resources.c knows.
mkdir -p "$out/resources/folder"
printf 'hello' > "$out/resources/folder/hello.txt"
printf '0123456789abcdefXYZ' > "$out/resources/digits.bin"
: > "$out/resources/empty.txt"

# build NAME PROJECT TARGET FORMAT [OPTION...]: builds a project for a chip in a pixel format,
# without warnings, with idf.py's options.
build()
{
    local name=$1 project=$2 target=$3 defaults=sdkconfig.defaults
    [ "$4" = RGB565_SWAPPED ] || defaults="$defaults;$PWD/tools/check/esp_idf/sdkconfig.rgb565"
    shift 4
    run "$name-build" idf.py -C "$project" -D IDF_TARGET="$target" -D SDKCONFIG_DEFAULTS="$defaults" "$@" build || return 1
    if grep -q 'warning:' "$out/$name-build.log"; then
        grep -A 5 'warning:' "$out/$name-build.log"
        echo "esp_idf.sh: $name builds with warnings"
        return 1
    fi
}

# drivers NAME PROJECT EXPECTED: checks which of the files with a board, its drivers, ESP-IDF's I2C and
# ADC drivers or its ring buffer a build has linked, from the list at the top of its map.
drivers()
{
    local map found
    map=$(echo "$2"/build/*.map)
    found=$(sed '/^Discarded input sections/,$d' "$map" |
        grep -oE '^[^ ]*(/libsr_backbuffer\.a\((board|buttons|motion|panel|power|serial|sr_esp32_board|touch)[a-z0-9_]*|/libesp_driver_i2c\.a\(i2c_master|/libesp_adc\.a\(adc_oneshot|/libesp_ringbuf\.a\(ringbuf)\.' |
        sed -E 's/.*\(//; s/\.$//' | sort -u | tr '\n' ' ')
    [ "$found" = "$3" ] || { echo "esp_idf.sh: $1 links \"$found\", not \"$3\""; return 1; }
}

# example TARGET FORMAT: builds the example for any panel, in a copy of the package, whose folder
# needs the component's name.
example()
{
    local name=esp_lcd_panel-$1-$2
    mkdir "$out/$name"
    cp -R "$out/sr_backbuffer" "$out/$name"
    build "$name" "$out/$name/sr_backbuffer/examples/esp_lcd_panel" "$1" "$2" || return 1
    drivers "$name" "$out/$name/sr_backbuffer/examples/esp_lcd_panel" "" || return 1
    echo "  ok      $name"
}

# touch_example: builds the example for a board with a touch screen, for each of its boards.
touch_example()
{
    local project=$out/board_touch/sr_backbuffer/examples/board_touch
    mkdir "$out/board_touch"
    cp -R "$out/sr_backbuffer" "$out/board_touch"
    build board_touch-lilygo "$project" esp32s3 RGB565_SWAPPED || return 1
    echo CONFIG_EXAMPLE_BOARD_WAVESHARE_S3_TOUCH_AMOLED_1_8=y >> "$project/sdkconfig.defaults"
    rm "$project/sdkconfig"
    build board_touch-waveshare "$project" esp32s3 RGB565_SWAPPED || return 1
    drivers board_touch-waveshare "$project" "board_waveshare_s3_touch_amoled_1_8 buttons_gpio i2c_master motion_qmi8658 panel_sh8601 power_axp2101 sr_esp32_board sr_esp32_board_i2c sr_esp32_board_input touch_cst816 touch_ft3x68 " || return 1
    echo "  ok      board_touch"
}

# refused NAME PROJECT ERROR: checks that a build fails with an error.
refused()
{
    ! idf.py -C "$2" build > "$out/$1.log" 2>&1 < /dev/null && tr -s ' \n' ' ' < "$out/$1.log" | grep -qF "$3" && return
    tail -n 15 "$out/$1.log"
    echo "esp_idf.sh: $1: the build passed, or didn't say \"$3\""
    return 1
}

# resources_example: builds the example with a resource pack, then with a file changed, and with each
# mistake that fails its build.
resources_example()
{
    local project=$out/resources_example/sr_backbuffer/examples/resources
    mkdir "$out/resources_example"
    cp -R "$out/sr_backbuffer" "$out/resources_example"
    build resources_example "$project" esp32s3 RGB565_SWAPPED || return 1
    drivers resources_example "$project" "adc_oneshot board_lilygo_t_display_s3_amoled_touch buttons_gpio i2c_master panel_rm67162 power_adc sr_esp32_board sr_esp32_board_i2c sr_esp32_board_input touch_cst816 " || return 1

    echo 'Another caption' > "$project/resources/caption.txt"
    run resources_example-changed idf.py -C "$project" build || return 1
    # The program has the partition's name, so it is resources.bin.
    if ! grep -q 'Another caption' "$project/build/resources.pack" ||
        [ "$(grep -cE '^(0x10000 resources.bin|0x310000 resources.pack)$' "$project/build/flash_args")" != 2 ]; then
        cat "$project/build/flash_args"
        echo "esp_idf.sh: resources_example: idf.py flash doesn't write the program and the changed file"
        return 1
    fi

    head -c 1048576 /dev/zero > "$project/resources/large.bin"
    refused resources_example-large "$project" "more than the 1048576 the partition holds" || return 1
    rm "$project/resources/large.bin"
    sed -i.old 's/^resources,/others,   /' "$project/partitions.csv"
    refused resources_example-partition "$project" "the partition table has no partition resources" || return 1
    mv "$project/partitions.csv.old" "$project/partitions.csv"
    mv "$project/resources" "$project/moved"
    refused resources_example-folder "$project" "there is no folder" || return 1
    echo "  ok      resources_example"
}

# boards: builds a program for a board without an I2C bus, then for the one with it, then for QEMU.
boards()
{
    cp -R tools/check/esp_idf "$out/boards"
    build boards-lilygo "$out/boards" esp32s3 RGB565_SWAPPED -D SR_CHECK_BOARD=sr_esp32_board_lilygo_t_display_s3 || return 1
    drivers boards-lilygo "$out/boards" "adc_oneshot board_lilygo_t_display_s3 buttons_gpio panel_st7789 power_adc ringbuf serial_uart serial_usb sr_esp32_board sr_esp32_board_input sr_esp32_board_serial " || return 1
    build boards-waveshare "$out/boards" esp32s3 RGB565_SWAPPED -D SR_CHECK_BOARD=sr_esp32_board_waveshare_s3_touch_amoled_1_8 || return 1
    drivers boards-waveshare "$out/boards" "board_waveshare_s3_touch_amoled_1_8 buttons_gpio i2c_master motion_qmi8658 panel_sh8601 power_axp2101 ringbuf serial_uart serial_usb sr_esp32_board sr_esp32_board_i2c sr_esp32_board_input sr_esp32_board_serial touch_cst816 touch_ft3x68 " || return 1
    build boards-qemu "$out/boards" esp32s3 RGB565_SWAPPED -D SR_CHECK_BOARD=sr_esp32_board_qemu || return 1
    drivers boards-qemu "$out/boards" "board_qemu panel_qemu ringbuf serial_uart serial_usb sr_esp32_board sr_esp32_board_input sr_esp32_board_serial " || return 1
    echo "  ok      boards"
}

# check TARGET FORMAT: builds the project, runs it and compares what it draws with a computer's
# pixels in the same format.
check()
{
    local name=$1-$2 expected found
    cp -R tools/check/esp_idf "$out/$name"
    cp tools/check/standalone.c "$out/$name/main"
    cp -R "$out/resources" "$out/$name"
    build "$name" "$out/$name" "$1" "$2" || return 1

    gcc -w -DSR_PIXEL_"$2" -Ilib/backbuffer -Ilib/sr_3d -Ilib/sr_3d_scene -Ilib/sr_assets \
        tools/check/standalone.c tools/check/standalone_libraries.c -o "$out/$name-computer" || return 1
    expected=$("$out/$name-computer") || return 1
    # One thread for both cores: with one each, QEMU itself crashes in a fifth of the runs on a busy
    # computer, when the program writes to flash. idf.py doesn't say so: the output just stops.
    run "$name-run" timeout 120 idf.py -C "$out/$name" qemu --qemu-extra-args="-no-reboot -accel tcg,thread=single" || return 1
    found=$(tr -d '\r' < "$out/$name-run.log" | grep -E '^([0-9a-f]{8}|text: [1-9][0-9]* pixels|(resources|standalone): 0)$' | tr '\n' ' ')
    case $found in
        "text: "*" pixels resources: 0 $expected standalone: 0 ") echo "  ok      $name: $found" ;;
        *) tail -n 40 "$out/$name-run.log"; echo "esp_idf.sh: $name printed \"$found\", not a text, resources: 0 and $expected"; return 1 ;;
    esac
}

# At the same time, as much of a build runs on one core.
boards & pids=$!
touch_example & pids="$pids $!"
resources_example & pids="$pids $!"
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
echo "esp_idf.sh: the component and its examples build, and it draws as it should"
