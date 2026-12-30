#!/bin/bash
# Type-checks the package's scripts, without opening Unity: compiles package/Runtime, then
# package/Editor against it, with Mono's csc against the assemblies of each Unity editor on this Mac
# that the package supports. The rest it does once, with the oldest of them. It runs PackCheck.cs, the
# exporter's pack writer on a prefab and a scene made by hand, and tools/assets/make_pack.py --view,
# which must load the pack and draw it: into PNG if given, to look at. Last it builds the package's
# libraries (native/), and checks that the live view's draws the pack's scene the same, and the C#
# bindings', through C#, as --view does in each of their pixel formats, XRGB8888 and SR_PIXEL_RGB565
# (BindingsCheck.cs); and what a pack's inspector and thumbnail show in each (InspectorCheck.cs).
# Prints the compiler's errors and warnings, and exits with the first failure's status.
#
#   unity_exporter/check.sh [--remote] [-v VERSION] [PNG]
#
# -v checks with that version alone, such as 6000.7.1f1.
#
# --remote builds Linux's and Windows' libraries too, on debian and in its Windows VM
# (native/remote.sh), and checks them there as their editors load them: in the Mono of debian's Unity
# of the version that the rest is done with, and in that of its Windows players (mono_host.c).
#
# KEEP=FOLDER keeps the pack, its ids and its drawings there, for check_player.sh.
#
# Needs Mono (csc, mono), a Unity editor on this Mac and the host's C compiler. Neither step runs
# what needs Unity, such as reading GameObjects: test an export in Unity before telling the user
# it works.
set -e
here=$(cd "$(dirname "$0")" && pwd)
. "$here/unity_versions.sh"
remote=
version=
while [ $# -gt 0 ]; do
    case $1 in
        --remote) remote=--remote ;;
        -v) version=${2?-v needs a version}; shift ;;
        *) break ;;
    esac
    shift
done
png=$1
versions=$(supported_versions)
if [ -n "$version" ]; then versions=$(echo "$versions" | grep -x -F -e "$version" || true); fi
if [ -z "$versions" ]; then
    echo "check.sh: no Unity ${version:-editor} that the package supports in $editors, which has:" $(/bin/ls "$editors" 2> /dev/null) >&2
    exit 1
fi
version=$(echo "$versions" | head -1)
if ! command -v csc > /dev/null; then
    echo "check.sh: no csc: install Mono (brew install mono)" >&2
    exit 1
fi
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
# Sets what the rest needs of a version of Unity.
use_unity() # VERSION
{
    local dll
    unity=$1
    # Where it has its assemblies and its Mono: Unity 6000.7 in a folder of their own.
    scripting=$editors/$unity/Unity.app/Contents
    if [ -d "$scripting/Resources/Scripting" ]; then scripting=$scripting/Resources/Scripting; fi
    references="-r:$scripting/NetStandard/ref/2.1.0/netstandard.dll"
    for dll in "$scripting"/Managed/UnityEngine/*.dll; do
        references="$references -r:$dll"
    done
    # Each UNITY_X_Y_OR_NEWER that the package asks for and Unity would define. For the type check alone:
    # to BindingsCheck.cs, UNITY_2022_3_OR_NEWER means that it runs in Unity.
    version_defines=$(grep -r -o -h -E --include='*.cs' 'UNITY_[0-9]+_[0-9]+_OR_NEWER' "$here/package" | sort -u |
        awk -F_ -v version="$unity" 'BEGIN { split(version, has, ".") }
            $2 + 0 < has[1] + 0 || ($2 + 0 == has[1] + 0 && $3 + 0 <= has[2] + 0) { print "-define:" $0 }')
}
# Unity's assemblies stand in for Mono's own (-nostdlib -noconfig); CS1701 and CS1702 are the
# version mismatches between them, which don't matter for a type check.
compile() # OUTPUT ARGUMENTS..., OUTPUT a file name in $out
{
    local name=$1 result=0
    shift
    csc -nologo -nostdlib -noconfig -unsafe -langversion:9 -nowarn:1701,1702 -out:"$out/$name" \
        $references "$@" > "$out/$name.txt" 2>&1 || result=$?
    grep -v '^$' "$out/$name.txt" || true
    if [ $result -eq 0 ]; then echo "${name%.*} compiles"; fi
    return $result
}
"$here/native/make_bindings.py" --check
runtime=("$here"/package/Runtime/*.cs "$here"/package/Runtime/Generated/*.cs)
# Compiles the package into $out, against the Unity of use_unity(). As in each kind of player: a
# desktop's, one that the library is compiled into, and one that has none, such as Mono's on Android.
# Then in each system's editor, whose assemblies have the names of their .asmdef files, which let the one
# see the other's internals.
compile_package()
{
    local others other system defines
    echo "compiling against Unity $unity"
    compile player.dll -t:library $version_defines -define:UNITY_STANDALONE "${runtime[@]}" &
    others=$!
    compile player_development.dll -t:library $version_defines -define:UNITY_STANDALONE,DEVELOPMENT_BUILD "${runtime[@]}" &
    others="$others $!"
    compile player_compiled_in.dll -t:library $version_defines -define:UNITY_IOS,ENABLE_IL2CPP "${runtime[@]}" &
    others="$others $!"
    compile player_without.dll -t:library $version_defines -define:UNITY_ANDROID,ENABLE_MONO "${runtime[@]}" &
    others="$others $!"
    compile player_rgb565.dll -t:library $version_defines -define:UNITY_STANDALONE,SR_PIXEL_RGB565 "${runtime[@]}" &
    others="$others $!"
    # In RGB565 in a folder of its own, as the assemblies' names are the same.
    for system in WIN LINUX OSX/rgb565 WIN/rgb565 LINUX/rgb565; do
        mkdir -p "$out/$system"
        {
            defines=UNITY_EDITOR,UNITY_EDITOR_${system%/*}
            if [ "${system#*/}" = rgb565 ]; then defines=$defines,SR_PIXEL_RGB565; fi
            compile $system/SrBackbuffer.dll -t:library $version_defines -define:$defines "${runtime[@]}"
            compile $system/SrBackbuffer.Editor.dll -t:library $version_defines -define:$defines -r:"$out/$system/SrBackbuffer.dll" \
                "$here"/package/Editor/*.cs
        } &
        others="$others $!"
    done
    compile SrBackbuffer.dll -t:library $version_defines -define:UNITY_EDITOR,UNITY_EDITOR_OSX "${runtime[@]}"
    compile SrBackbuffer.Editor.dll -t:library $version_defines -define:UNITY_EDITOR,UNITY_EDITOR_OSX -r:"$out/SrBackbuffer.dll" \
        "$here"/package/Editor/*.cs
    for other in $others; do wait $other; done
}
# One version after another, as each takes all of the processor. The oldest is last, as the rest uses its
# assemblies in $out.
for other in $(echo "$versions" | sort -r -V); do
    use_unity $other
    compile_package
done
compile PackCheck.exe -t:exe -r:"$out/SrBackbuffer.Editor.dll" "$here/PackCheck.cs"
export MONO_PATH="$scripting/Managed/UnityEngine:$scripting/Managed"
mono "$out/PackCheck.exe" "$out/SrBackbuffer.Editor.dll" "$out/check.srpack" "$out/check_assets.h"
# What doesn't wait for anything else, at the same time.
"$here/../tools/assets/make_pack.py" --view "$out/check.srpack" "${png:-$out/check.png}" "$out/check_assets.h" --time 0.5 &
view=$!
"$here/../tools/assets/make_pack.py" --view "$out/check.srpack" "$out/check.ppm" "$out/check_assets.h" --time 0.5 --xrgb8888 &
view_xrgb8888=$!
"$here/../tools/assets/make_pack.py" --view "$out/check.srpack" "$out/check_rgb565.ppm" "$out/check_assets.h" --time 0.5 &
view_rgb565=$!
"$here/native/build.sh" $remote
bindings_check() # OUTPUT SYSTEM [DEFINES], against the SrBackbuffer.dll beside it
{
    compile "$1" -t:exe -define:UNITY_EDITOR,UNITY_EDITOR_$2${3:+,$3} -r:"$(dirname "$out/$1")/SrBackbuffer.dll" \
        "$here/BindingsCheck.cs" "$here/native/generated/Layouts.cs" "$out/check_assets.cs"
}
inspector_check() # OUTPUT, against the SrBackbuffer.dll beside it
{
    compile "$1" -t:exe -r:"$(dirname "$out/$1")/SrBackbuffer.dll" "$here/InspectorCheck.cs" "$here"/package/Editor/Pack{Contents,Picture}.cs
}
inspector_check InspectorCheck.exe &
checks=$!
inspector_check OSX/rgb565/InspectorCheck.exe &
checks="$checks $!"
bindings_check OSX/rgb565/BindingsCheck.exe OSX SR_PIXEL_RGB565 &
checks="$checks $!"
bindings_check BindingsCheck.exe OSX
for check in $checks; do wait $check; done
wait $view
wait $view_xrgb8888
wait $view_rgb565
echo "the pack loads"
others=
if [ -n "$remote" ]; then
    . "$here/check_remote.sh"
    check_linux &
    others=$!
    check_windows &
    others="$others $!"
fi
"$here/native/check.py" "$out/check.srpack" "${png:-$out/check.png}" 0.5
# On Unity's own Mono, which is of this Mac's processor, as the library is.
check_mac() # FOLDER LIBRARY VIEW
{
    "$scripting/MonoBleedingEdge/bin/mono" "$1/InspectorCheck.exe" "$here/package/Runtime/Plugins/$2" "$out/check.srpack" \
        "$here"/../apps/ruin_dash/resources/ruin_dash{,_fonts}.srpack &&
        "$scripting/MonoBleedingEdge/bin/mono" "$1/BindingsCheck.exe" "$here/package/Runtime/Plugins/$2" "$out/check.srpack" "$3" 0.5
}
check_mac "$out" libsr_unity_development.dylib "$out/check.ppm" &
others="$others $!"
check_mac "$out/OSX/rgb565" libsr_unity_rgb565_development.dylib "$out/check_rgb565.ppm" &
others="$others $!"
failed=0
for other in $others; do wait $other || failed=1; done
[ $failed = 0 ]
if [ -n "$KEEP" ]; then cp "$out"/check.srpack "$out"/check{,_rgb565}.ppm "$out"/check_assets.cs "$KEEP/"; fi
