#!/bin/bash
# Type-checks MeshExporter.cs and TriangleStripper.cs, and apart from them sync/ExporterSync.cs (an
# assembly of its own in Unity), without opening Unity: compiles them with Mono's csc against the
# assemblies of the Unity editor the exporting project uses (its
# ProjectSettings/ProjectVersion.txt), else of the newest editor Unity Hub installed. Prints the
# compiler's errors and warnings, and exits with its status.
#
#   mesh_3d_unity_exporter/check.sh
#
# Needs Mono (csc) and a Unity editor on this Mac. Compiling isn't running: test an export in
# Unity before telling the user it works.
set -e
here=$(cd "$(dirname "$0")" && pwd)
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
compile() # NAME SOURCES...
{
    local name=$1 result=0
    shift
    csc -nologo -nostdlib -noconfig -langversion:9 -t:library -nowarn:1701,1702 -out:"$out/$name.dll" \
        $references "$@" > "$out/log.txt" 2>&1 || result=$?
    grep -v '^$' "$out/log.txt" || true
    if [ $result -eq 0 ]; then echo "$name compiles"; else status=$result; fi
}
compile exporter "$here/MeshExporter.cs" "$here/TriangleStripper.cs"
compile ExporterSync "$here/sync/ExporterSync.cs"
exit $status
