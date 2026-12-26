#!/bin/bash
# Type-checks SrFade.cs, MeshExporter.cs and TriangleStripper.cs, ExportTest.cs against them, and
# apart from them sync/ExporterSync.cs (an assembly of its own in Unity), without opening Unity: compiles
# them with Mono's csc against the assemblies of the Unity editor the exporting project uses (its
# ProjectSettings/ProjectVersion.txt), else of the newest editor Unity Hub installed. Then runs
# PackCheck.cs, the exporter's pack writer on a prefab and a scene made by hand, and
# tools/assets/make_pack.py --view, which must load the pack and draw it: into PNG if given, to
# look at. Prints the compiler's errors and warnings, and exits with the first failure's status.
#
#   mesh_3d_unity_exporter/check.sh [PNG]
#
# Needs Mono (csc, mono), a Unity editor on this Mac and the host's C compiler. Neither step runs
# what needs Unity, such as reading GameObjects: test an export in Unity before telling the user
# it works.
set -e
here=$(cd "$(dirname "$0")" && pwd)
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
status=0
compile() # OUTPUT ARGUMENTS..., OUTPUT a file name in $out
{
    local name=$1 result=0
    shift
    csc -nologo -nostdlib -noconfig -langversion:9 -nowarn:1701,1702 -out:"$out/$name" \
        $references "$@" > "$out/log.txt" 2>&1 || result=$?
    grep -v '^$' "$out/log.txt" || true
    if [ $result -eq 0 ]; then echo "${name%.*} compiles"; else status=$result; fi
}
compile SrFade.dll -t:library "$here/SrFade.cs"
[ $status -eq 0 ] || exit $status
compile exporter.dll -t:library -r:"$out/SrFade.dll" "$here/MeshExporter.cs" "$here/TriangleStripper.cs"
compile ExporterSync.dll -t:library "$here/sync/ExporterSync.cs"
compile ExportTest.dll -t:library -r:"$out/exporter.dll" -r:"$out/SrFade.dll" "$here/ExportTest.cs"
[ $status -eq 0 ] || exit $status
compile PackCheck.exe -t:exe -r:"$out/exporter.dll" "$here/PackCheck.cs"
[ $status -eq 0 ] || exit $status
MONO_PATH="$contents/Managed/UnityEngine:$contents/Managed" mono "$out/PackCheck.exe" "$out/exporter.dll" "$out/check.srpack" "$out/check_assets.h"
"$here/../tools/assets/make_pack.py" --view "$out/check.srpack" "${png:-$out/check.png}" "$out/check_assets.h" --time 0.5
echo "the pack loads"
exit $status
