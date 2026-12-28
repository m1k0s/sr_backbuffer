#!/bin/bash
# Checks the headers as a user has them: copied out of the repository, without its build flags, in
# C or C++ (macOS, Linux). It takes a few seconds:
#
#   tools/check/standalone.sh [COMPILER...]    clang and gcc by default, those installed; one that
#                                              is named must be
#
# With each compiler, in each pixel format:
#   - standalone_libraries.c (the implementations) and standalone.c (a program that uses them) build
#     as C99 and as C++20, with no warning but those that the README says to turn off
#   - the program runs, linked with the implementations of either language, and draws the same
#     pixels with every compiler and in both languages
# and these don't build:
#   - a header beside another release's sr_backbuffer.h
#   - 0.9's names of the pixel formats
#
# Everything goes to build/standalone, a folder for each compiler and format.
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=$here/build/standalone
case $1 in
    -*) sed -n '2,/^set -e/p' "$0" | sed '$d' | sed 's/^# \{0,1\}//' >&2; exit 2 ;;
esac

# The flags that the README's "Using the libraries" gives: those of the file with the implementations,
# and those of any other file in C++, where the arguments left out of a call count as missing fields.
warnings="-Wall -Wextra -Werror"
libraries_flags="-Wno-unused-parameter -Wno-missing-field-initializers -Wno-implicit-fallthrough"
cpp_flags="-Wno-missing-field-initializers"

compilers=$*
if [ -z "$compilers" ]; then
    for cc in clang gcc; do
        # macOS's gcc is clang.
        if ! command -v $cc > /dev/null || { [ $cc = gcc ] && gcc --version 2>&1 | grep -q clang; }; then
            echo "standalone.sh: no $cc here"
        else
            compilers="$compilers $cc"
        fi
    done
fi
[ -n "$compilers" ] || { echo "standalone.sh: no compiler" >&2; exit 1; }

rm -rf "$out"
mkdir -p "$out/headers" "$out/other_release"
cp "$here"/../../lib/*/*.h "$out/headers"
cp "$here"/standalone.c "$here"/standalone_libraries.c "$out"
cd "$out"

# cpp_compiler CC: the C++ compiler beside a C one: clang++ for clang, g++-14 for gcc-14.
cpp_compiler()
{
    local name=${1##*/} folder=
    [ "$name" = "$1" ] || folder=${1%/*}/
    case $name in
        *clang*) echo "$folder${name/clang/clang++}" ;;
        *) echo "$folder${name/gcc/g++}" ;;
    esac
}

# build CC FORMAT FOLDER FLAGS...: builds the program and the implementations with FLAGS in both
# languages, and runs each pair of them, adding a line to FOLDER/hashes: FORMAT, the hash of the
# pixels, and what drew them.
build()
{
    local cc=$1 cpp format=$2 folder=$3 language compiler flags libraries program hash
    shift 3
    cpp=$(cpp_compiler "$cc")
    for language in c99 c++20; do
        compiler=$cc
        flags=
        if [ $language = c++20 ]; then
            compiler="$cpp -x c++"
            flags=$cpp_flags
        fi
        $compiler -std=$language $warnings $libraries_flags "$@" -Iheaders \
            -c standalone_libraries.c -o "$folder/libraries_$language.o" || return 1
        $compiler -std=$language $warnings $flags "$@" -Iheaders -c standalone.c -o "$folder/program_$language.o" || return 1
    done
    for libraries in c99 c++20; do
        for program in c99 c++20; do
            "$cpp" "$folder/program_$program.o" "$folder/libraries_$libraries.o" -o "$folder/run_${program}_$libraries" || return 1
            hash=$("$folder/run_${program}_$libraries") || { echo "$folder/run_${program}_$libraries failed"; return 1; }
            echo "$format $hash $folder, the program in $program, the implementations in $libraries" >> "$folder/hashes"
        done
    done
}

# refused CC HEADERS HEADER MESSAGE FLAGS...: fails unless including HEADER, from the folder
# HEADERS, stops the build with MESSAGE.
refused()
{
    local cc=$1 headers=$2 header=$3 message=$4 log
    shift 4
    if log=$(echo "#include \"$header\"" | "$cc" "$@" -I"$headers" -E -x c - 2>&1 > /dev/null); then
        echo "$cc takes $header from $headers${*:+ with $*}, which should stop with: $message"
        return 1
    fi
    case $log in
        *"$message"*) ;;
        *) printf '%s\n' "$cc refuses $header from $headers${*:+ with $*} without saying \"$message\":" "$log"; return 1 ;;
    esac
}

# What must not build. The other release is this one with another patch number.
version=$(awk '$2 ~ /^SR_BACKBUFFER_VERSION_(MAJOR|MINOR|PATCH)$/ { printf "%s%s", dot, $3; dot = "." }' headers/sr_backbuffer.h)
cp headers/*.h other_release
sed 's/^\(#define SR_BACKBUFFER_VERSION_PATCH\) .*/\1 99/' headers/sr_backbuffer.h > other_release/sr_backbuffer.h
refusals()
{
    local cc=$1 header name failed=0
    for header in sr_3d.h sr_3d_scene.h sr_assets.h nuklear_backbuffer.h; do
        refused "$cc" other_release $header "$header needs the sr_backbuffer.h of its own release, $version" || failed=1
    done
    for name in SR_PIXEL_888 SR_PIXEL_565 SR_PIXEL_565_SWAP16; do
        refused "$cc" headers sr_backbuffer.h "$name is SR_PIXEL_" -D$name || failed=1
    done
    return $failed
}

# start NAME COMMAND...: runs COMMAND in the background, its output in NAME's log.
names=
pids=
start()
{
    names="$names $1"
    mkdir -p "$1"
    "${@:2}" > "$1/log" 2>&1 &
    pids="$pids $!"
}
for cc in $compilers; do
    name=${cc##*/}
    command -v "$cc" > /dev/null || { echo "standalone.sh: no $cc here" >&2; exit 1; }
    for format in XRGB8888 RGB565 RGB565_SWAPPED; do
        start "$name-$format" build "$cc" $format "$name-$format" -DSR_PIXEL_$format
    done
    # The default format, and a release build's code.
    start "$name-default" build "$cc" RGB565_SWAPPED "$name-default" -DNDEBUG
    start "$name-refusals" refusals "$cc"
done

failed=0
set -- $names
for pid in $pids; do
    if ! wait "$pid"; then
        echo "standalone.sh: $1 failed:"
        sed 's/^/  /' "$1/log"
        failed=1
    fi
    shift
done
[ $failed = 0 ] || exit 1

cat */hashes | sort > hashes
for format in XRGB8888 RGB565 RGB565_SWAPPED; do
    if [ "$(awk -v format=$format '$1 == format { print $2 }' hashes | uniq | wc -l)" -ne 1 ]; then
        echo "standalone.sh: the pixels differ in $format:"
        awk -v format=$format '$1 == format' hashes | sed 's/^/  /'
        failed=1
    fi
done
[ $failed = 0 ] || exit 1
echo "standalone.sh: the headers $version build alone as C99 and C++20, and draw the same, with" $compilers
