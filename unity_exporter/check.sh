#!/bin/bash
# Type-checks the package's scripts, without opening Unity: compiles package/Runtime, then
# package/Editor against it, with Mono's csc against the assemblies of the Unity editor the
# exporting project uses (its ProjectSettings/ProjectVersion.txt), else of the newest editor Unity
# Hub installed. Then runs PackCheck.cs, the exporter's pack writer on a prefab and a scene made by
# hand, and tools/assets/make_pack.py --view, which must load the pack and draw it: into PNG if
# given, to look at. Last it builds the package's libraries (native/), and checks that the live
# view's draws the pack's scene the same, and the C# bindings', through C#, as --view does in each
# of their pixel formats, XRGB8888 and SR_PIXEL_RGB565 (BindingsCheck.cs); and what a pack's
# inspector and thumbnail show in each (InspectorCheck.cs). Prints the compiler's errors and
# warnings, and exits with the first failure's status.
#
#   unity_exporter/check.sh [--remote] [PNG]
#
# --remote builds Linux's and Windows' libraries too, on debian and in its Windows VM
# (native/remote.sh), and checks them there as their editors load them: in the Mono of debian's Unity,
# which is of the same version, and in that of Unity's Windows players (mono_host.c).
#
# KEEP=FOLDER keeps the pack, its ids and its drawings there, for check_player.sh.
#
# Needs Mono (csc, mono), a Unity editor on this Mac and the host's C compiler. Neither step runs
# what needs Unity, such as reading GameObjects: test an export in Unity before telling the user
# it works.
set -e
here=$(cd "$(dirname "$0")" && pwd)
remote=
if [ "$1" = --remote ]; then
    remote=--remote
    shift
fi
png=$1
editors=/Applications/Unity/Hub/Editor
project_version=~/Personal-Unity/Crash/ProjectSettings/ProjectVersion.txt
version=
if [ -f "$project_version" ]; then
    version=$(awk '/^m_EditorVersion:/ { print $2 }' "$project_version")
fi
if [ -z "$version" ] || [ ! -d "$editors/$version" ]; then
    version=$(ls "$editors" 2>/dev/null | sort -V | tail -1)
fi
if [ -z "$version" ]; then
    echo "check.sh: no Unity editor in $editors" >&2
    exit 1
fi
if ! command -v csc > /dev/null; then
    echo "check.sh: no csc: install Mono (brew install mono)" >&2
    exit 1
fi
contents=$editors/$version/Unity.app/Contents
references="-r:$contents/NetStandard/ref/2.1.0/netstandard.dll"
for dll in "$contents"/Managed/UnityEngine/*.dll; do
    references="$references -r:$dll"
done
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
echo "compiling against Unity $version"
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
# As in each kind of player: a desktop's, one that the library is compiled into, and one that has none,
# such as Mono's on Android. Then in each system's editor, whose assemblies have the names of their
# .asmdef files, which let the one see the other's internals.
compile player.dll -t:library -define:UNITY_STANDALONE "${runtime[@]}" &
others=$!
compile player_development.dll -t:library -define:UNITY_STANDALONE,DEVELOPMENT_BUILD "${runtime[@]}" &
others="$others $!"
compile player_compiled_in.dll -t:library -define:UNITY_IOS,ENABLE_IL2CPP "${runtime[@]}" &
others="$others $!"
compile player_without.dll -t:library -define:UNITY_ANDROID,ENABLE_MONO "${runtime[@]}" &
others="$others $!"
compile player_rgb565.dll -t:library -define:UNITY_STANDALONE,SR_PIXEL_RGB565 "${runtime[@]}" &
others="$others $!"
# In RGB565 in a folder of its own, as the assemblies' names are the same.
for system in WIN LINUX OSX/rgb565 WIN/rgb565 LINUX/rgb565; do
    mkdir -p "$out/$system"
    {
        defines=UNITY_EDITOR,UNITY_EDITOR_${system%/*}
        if [ "${system#*/}" = rgb565 ]; then defines=$defines,SR_PIXEL_RGB565; fi
        compile $system/SrBackbuffer.dll -t:library -define:$defines "${runtime[@]}"
        compile $system/SrBackbuffer.Editor.dll -t:library -define:$defines -r:"$out/$system/SrBackbuffer.dll" "$here"/package/Editor/*.cs
    } &
    others="$others $!"
done
compile SrBackbuffer.dll -t:library -define:UNITY_EDITOR,UNITY_EDITOR_OSX "${runtime[@]}"
compile SrBackbuffer.Editor.dll -t:library -define:UNITY_EDITOR,UNITY_EDITOR_OSX -r:"$out/SrBackbuffer.dll" "$here"/package/Editor/*.cs
for other in $others; do wait $other; done
compile PackCheck.exe -t:exe -r:"$out/SrBackbuffer.Editor.dll" "$here/PackCheck.cs"
export MONO_PATH="$contents/Managed/UnityEngine:$contents/Managed"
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
    "$contents/MonoBleedingEdge/bin/mono" "$1/InspectorCheck.exe" "$here/package/Runtime/Plugins/$2" "$out/check.srpack" \
        "$here"/../apps/ruin_dash/resources/ruin_dash{,_fonts}.srpack &&
        "$contents/MonoBleedingEdge/bin/mono" "$1/BindingsCheck.exe" "$here/package/Runtime/Plugins/$2" "$out/check.srpack" "$3" 0.5
}
check_mac "$out" libsr_unity_development.dylib "$out/check.ppm" &
others="$others $!"
check_mac "$out/OSX/rgb565" libsr_unity_rgb565_development.dylib "$out/check_rgb565.ppm" &
others="$others $!"
failed=0
for other in $others; do wait $other || failed=1; done
[ $failed = 0 ]
if [ -n "$KEEP" ]; then cp "$out"/check.srpack "$out"/check{,_rgb565}.ppm "$out"/check_assets.cs "$KEEP/"; fi
