#!/bin/bash
# Checks the C# bindings in Mac players: packs the package (native/package.sh), makes a scratch project
# that has it from the .tgz for Mono and one for IL2CPP, builds each as a Development Build and as a
# released player, and runs BindingsCheck.cs in them (PlayerCheck.cs). Each must have the one library that
# is meant for it. Mono's run on both of a Mac's processors, if this one has Rosetta. No window opens.
#
#   unity_exporter/check_player.sh [UNITY_VERSION]
#
# Needs what check.sh does, which it runs first for its pack, and Unity's Mac Build Support (IL2CPP).
# The projects stay in native/build/players/, with Unity's logs and the players' reports.
set -e
here=$(cd "$(dirname "$0")" && pwd)
version=${1:-$(awk '/^m_EditorVersion:/ { print $2 }' ~/Personal-Unity/Crash/ProjectSettings/ProjectVersion.txt)}
unity=/Applications/Unity/Hub/Editor/$version/Unity.app/Contents
players=$here/native/build/players/$version
mkdir -p "$players"
KEEP=$players "$here/check.sh" > "$players/check.log" 2>&1 || { cat "$players/check.log"; exit 1; }
"$here/native/package.sh" "$players/package.tgz" > /dev/null

make_project() # FOLDER
{
    local project=${1:?} module number
    mkdir -p "$project/Assets/Resources" "$project/Packages" "$project/ProjectSettings"
    cp "$here/BindingsCheck.cs" "$here/PlayerCheck.cs" "$here/native/generated/Layouts.cs" "$players/check_assets.cs" "$project/Assets/"
    cp "$players/check.srpack" "$project/Assets/Resources/"
    echo '{ "name": "BindingsCheck", "references": ["SrBackbuffer"], "allowUnsafeCode": true }' > "$project/Assets/BindingsCheck.asmdef"
    echo "m_EditorVersion: $version" > "$project/ProjectSettings/ProjectVersion.txt"
    # All of Unity's own modules, and the package.
    {
        echo '{ "dependencies": {'
        for module in "$unity"/Resources/PackageManager/BuiltInPackages/com.unity.{modules.*,ugui}/package.json; do
            number=$(sed -n 's/^ *"version": "\(.*\)",*$/\1/p' "$module")
            if [ -n "$number" ]; then echo "\"$(basename "$(dirname "$module")")\": \"$number\","; fi
        done
        echo "\"com.steliaros.sr_backbuffer.unity\": \"file:$players/package.tgz\" } }"
    } > "$project/Packages/manifest.json"
    # What the last run left of the package and its players.
    rm -rf "${project:?}/Packages/packages-lock.json" "${project:?}"/Library/PackageCache/com.steliaros.*
    rm -rf "${project:?}/development.app" "${project:?}/release.app"
}

check_backend() # mono|il2cpp
{
    local backend=$1 project=$players/$1 failed=0 kind app wanted found run
    make_project "$project"
    # From a folder that lasts, as whatever Unity starts and leaves running keeps it.
    if ! (cd ~ && "$unity/MacOS/Unity" -batchmode -projectPath "$project" -executeMethod PlayerCheck.Build -backend $backend -logFile "$project/build.log"); then
        grep -E -A 3 'error|Exception' "$project/build.log" | head -20
        echo "$backend: doesn't build: $project/build.log"
        return 1
    fi
    for kind in development release; do
        app=$project/$kind.app/Contents
        wanted=libsr_unity.dylib
        if [ $kind = development ]; then wanted=libsr_unity_development.dylib; fi
        found=$(cd "$app/PlugIns" && echo libsr_*)
        if [ "$found" != "$wanted" ]; then
            echo "$backend $kind: has $found, not $wanted"
            failed=1
        fi
        for run in "" "arch -x86_64"; do
            if [ -n "$run" ] && { [ $backend = il2cpp ] || [ "$(uname -m)" != arm64 ] || ! $run /usr/bin/true 2> /dev/null; }; then continue; fi
            rm -f "$project/report.txt"
            (cd ~ && $run "$app/MacOS/"* -batchmode -nographics -logFile "$project/$kind.log" \
                -check "$players/check.srpack" "$players/check.ppm" 0.5 -report "$project/report.txt" > /dev/null) || failed=1
            echo "$backend $kind: $(cat "$project/report.txt" 2> /dev/null || echo "no report: $project/$kind.log")"
        done
    done
    return $failed
}

check_backend mono &
mono=$!
result=0
check_backend il2cpp || result=1
wait $mono || result=1
exit $result
