#!/bin/bash
# Runs a C# test in Unity's editor, on a Mac, for what check.sh can't reach: GameObjects, menus,
# windows, an import. The editor opens no window of its own, in an empty project or a fresh copy of
# one, which stays as it is, with this checkout's package, built first.
#
#   unity_exporter/run_in_unity.sh [options] CLASS.METHOD [FILE.cs ...] [-- ARGUMENT ...]
#
#   -p PROJECT    the project to copy, for a test that needs its assets: an empty one by default
#   -v VERSION    the editor, such as 6000.7.1f1: by default the project's, else the newest here
#   -c CHECKOUT   another checkout, whose package it has instead, to compare with; not built
#   -k            go on with the project as the last run left it, rather than from a fresh one
#   -s SECONDS    how long it may take, 300 by default
#   -w            with the editor's window: only then does it have the account that Unity Hub is signed in to
#
# The FILEs go into the project's Assets/Editor, with EditorTest.cs, which calls the static method, of one
# of them or of the package, such as SR.Editor.ExportTest.Batch, and has what a test needs: checks,
# windows, clicks and pictures (its header has an example). The ARGUMENTs reach the test through
# EditorTest.Argument.
#
# Prints what the test said, or why it didn't run: the compiler's errors, an exception. Exits with 1
# if a check failed. The project, with whatever the test wrote by a relative path, stays in
# native/build/editor/VERSION/project/, and Unity's log beside it: one run of a version at a time.
set -e
here=$(cd "$(dirname "$0")" && pwd)
editors=/Applications/Unity/Hub/Editor      # where Unity Hub installs them
usage() { sed -n 's/^#   \(unity_exporter.*\)/usage: \1/p' "$here/run_in_unity.sh" >&2; exit 2; }
source= version= own_version= package= keep=false seconds=300 window=-batchmode
while getopts p:v:c:ks:w option; do
    case $option in
        p) source=$(cd "$OPTARG" && pwd) ;;
        v) version=$OPTARG ;;
        c) package=$(cd "$OPTARG/unity_exporter/package" && pwd) ;;
        k) keep=true ;;
        s) seconds=$OPTARG ;;
        w) window= ;;
        *) usage ;;
    esac
done
shift $((OPTIND - 1))
test=$1
case $test in *.*) shift ;; *) usage ;; esac
files=("$here/EditorTest.cs")
while [ $# -gt 0 ] && [ "$1" != -- ]; do files+=("$1"); shift; done
if [ $# -gt 0 ]; then shift; fi

if [ -n "$source" ]; then own_version=$(awk '/^m_EditorVersion:/ { print $2 }' "$source/ProjectSettings/ProjectVersion.txt"); fi
installed=$(/bin/ls "$editors" 2> /dev/null | sort -V | xargs)
version=${version:-${own_version:-${installed##* }}}
unity=$editors/$version/Unity.app/Contents
if [ ! -x "$unity/MacOS/Unity" ]; then
    echo "run_in_unity.sh: no Unity ${version:-editor} in $editors, which has ${installed:-none}" >&2
    exit 1
fi
folder=$here/native/build/editor/$version
project=$folder/project
if [ -z "$package" ]; then
    package=$here/package
    # One at a time, as runs of two versions build in the same folders.
    mkdir -p "$folder"
    lockf -k "$here/native/build/editor/build.lock" "$here/native/build.sh" > "$folder/build.log" 2>&1 || { cat "$folder/build.log"; exit 1; }
fi

if pgrep -f -- "-projectPath $project " > /dev/null; then
    echo "run_in_unity.sh: another run has $project open" >&2
    exit 1
fi
if ! $keep || [ ! -d "$project" ]; then
    rm -rf "${folder:?}/project"
    mkdir -p "$project"
    # Not Temp, which says that an editor has the project open. Copies that share their blocks.
    for part in Assets Packages ProjectSettings UserSettings Library; do
        if [ -z "$source" ]; then break; fi
        if [ $part = Library ] && [ "$version" != "$own_version" ]; then continue; fi
        if [ -d "$source/$part" ]; then cp -c -R "$source/$part" "$project/"; fi
    done
    mkdir -p "$project/Packages" "$project/ProjectSettings"
    echo "m_EditorVersion: $version" > "$project/ProjectSettings/ProjectVersion.txt"
fi
# The package, and of Unity's own modules those that this version has, as another would stop it: all of
# them in an empty project.
python3 - "$project/Packages/manifest.json" "$unity/Resources/PackageManager/BuiltInPackages" "$package" <<'EOF'
import json, os, sys

path, built_in, package = sys.argv[1:]


def read(file):
    with open(file, encoding='utf-8') as f:
        return json.load(f)


modules = [name for name in sorted(os.listdir(built_in))
           if name.startswith('com.unity.modules.') and os.path.exists(os.path.join(built_in, name, 'package.json'))]
if os.path.exists(path):
    manifest = read(path)
else:
    manifest = {'dependencies': {name: read(os.path.join(built_in, name, 'package.json'))['version'] for name in modules}}
used = manifest.setdefault('dependencies', {})
for name in [name for name in used if name.startswith('com.unity.modules.') and name not in modules]:
    del used[name]
used['com.steliaros.sr_backbuffer.unity'] = f'file:{package}'
with open(path, 'w', encoding='utf-8') as f:
    json.dump(manifest, f, indent=2)
EOF
mkdir -p "$project/Assets/Editor"
cp "${files[@]}" "$project/Assets/Editor/"

rm -f "$folder/report.txt" "$folder/unity.log"
started=$SECONDS
# From a folder that lasts, as whatever Unity starts and leaves running keeps it.
(cd ~ && exec "$unity/MacOS/Unity" $window -projectPath "$project" -executeMethod EditorTest.Start -test "$test" \
    -report "$folder/report.txt" -seconds "$seconds" -logFile "$folder/unity.log" "$@") > /dev/null 2>&1 &
process=$!
trap 'kill $process 2> /dev/null' EXIT
while kill -0 $process 2> /dev/null && [ $((SECONDS - started)) -lt $((seconds + 30)) ]; do sleep 0.5; done
if kill -0 $process 2> /dev/null; then
    kill -9 $process
    echo "stopped, as it took over $seconds s"
    if [ -z "$window" ]; then echo "Is a dialog of Unity's open? A version's first start shows its terms, for the user alone to accept: open it from Unity Hub."; fi
fi
status=0
wait $process 2> /dev/null || status=$?
trap - EXIT

if [ -f "$folder/report.txt" ]; then sed "s|$project/||" "$folder/report.txt"; fi
if [ $status != 0 ] && ! grep -q '^FAILED' "$folder/report.txt" 2> /dev/null; then
    # A line is logged once for each time that Unity compiles.
    grep -E -A 2 'error CS|Exception|error occurred while resolving|executeMethod (class|method)|another Unity instance|No valid Unity Editor license' \
        "$folder/unity.log" | awk '!seen[$0]++' | head -20
fi
echo "$version $test: $([ $status = 0 ] && echo passed || echo "FAILED, exit status $status") in $((SECONDS - started)) s ($folder/unity.log)"
[ $status = 0 ]
