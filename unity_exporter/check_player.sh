#!/bin/bash
# Checks the C# bindings in Mac players: packs the package (native/package.sh), makes a scratch project
# that has it from the .tgz for Mono and one for IL2CPP, builds each as a Development Build and as a
# released player, and runs BindingsCheck.cs in them (PlayerCheck.cs). Each must have the one library that
# is meant for it. Mono's run on both of a Mac's processors, if this one has Rosetta. No window opens.
#
#   unity_exporter/check_player.sh [--remote] [UNITY_VERSION]
#
# --remote checks Windows and Linux players with Mono too, from a package with the three systems'
# libraries, and runs them in debian's Windows VM and on debian (native/remote.sh). A Mac's Unity can't
# build theirs with IL2CPP.
#
# Needs what check.sh does, which it runs first for its pack, and Unity's Mac Build Support (IL2CPP).
# --remote needs its Windows and Linux Build Support (Mono), and leaves out one that isn't there.
# The projects stay in native/build/players/, with Unity's logs and the players' reports.
set -e
here=$(cd "$(dirname "$0")" && pwd)
remote=
if [ "$1" = --remote ]; then
    remote=--remote
    shift
fi
version=${1:-$(awk '/^m_EditorVersion:/ { print $2 }' ~/Personal-Unity/Crash/ProjectSettings/ProjectVersion.txt)}
unity=/Applications/Unity/Hub/Editor/$version/Unity.app/Contents
players=$here/native/build/players/$version
mkdir -p "$players"
KEEP=$players "$here/check.sh" $remote > "$players/check.log" 2>&1 || { cat "$players/check.log"; exit 1; }
"$here/native/package.sh" $remote "$players/package.tgz" > /dev/null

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
    rm -rf "${project:?}"/{development,release}{,.app}
}

build_players() # NAME BACKEND TARGET, in the project NAME
{
    local project=$players/$1
    make_project "$project"
    # From a folder that lasts, as whatever Unity starts and leaves running keeps it.
    if ! (cd ~ && "$unity/MacOS/Unity" -batchmode -projectPath "$project" -buildTarget "$3" -executeMethod PlayerCheck.Build -backend "$2" -logFile "$project/build.log"); then
        grep -E -A 3 'error|Exception' "$project/build.log" | head -20
        echo "$1: doesn't build: $project/build.log"
        return 1
    fi
}

check_library() # NAME KIND FOLDER RELEASED DEVELOPMENT: that the player has the one library that is meant for it
{
    local wanted=$4 found
    if [ "$2" = development ]; then wanted=$5; fi
    found=$(cd "$3" && find . -name '*sr_*' -type f -exec basename {} \;)
    if [ "$found" = "$wanted" ]; then return 0; fi
    echo "$1 $2: has $found, not $wanted"
    return 1
}

check_backend() # mono|il2cpp, on the Mac
{
    local backend=$1 project=$players/$1 failed=0 kind app run
    build_players $backend $backend OSXUniversal || return 1
    for kind in development release; do
        app=$project/$kind.app/Contents
        check_library $backend $kind "$app/PlugIns" libsr_unity.dylib libsr_unity_development.dylib || failed=1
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

# A Windows player's arguments, or a Linux one's, run beside check.srpack and check.ppm.
arguments="-batchmode -nographics -check check.srpack check.ppm 0.5"

check_windows_players()
{
    local project=$players/windows failed=0 kind
    build_players windows mono Win64 || return 1
    for kind in development release; do
        check_library windows $kind "$project/$kind/check_Data/Plugins" sr_unity.dll sr_unity_development.dll || failed=1
    done
    on_linux "mkdir -p 'vm/unity/$checkout/players'" &&
        rsync -a --delete "$project/development" "$project/release" "$players/check.srpack" "$players/check.ppm" "$linux:vm/unity/$checkout/players/" &&
        on_windows "robocopy Z:\\unity\\$checkout\\players C:\\unity\\$checkout\\players /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
            Set-Location C:\\unity\\$checkout\\players
            \$failed = 0
            foreach (\$kind in 'development', 'release') {
                \$player = Start-Process -FilePath \"\$kind\\check.exe\" -ArgumentList '$arguments -logFile', \"\$kind.log\", '-report', \"\$kind.txt\" -PassThru
                if (!\$player.WaitForExit(120000)) { \$player.Kill() }
                if (Test-Path \"\$kind.txt\") { \"windows \${kind}: \" + (Get-Content -Raw \"\$kind.txt\").Trim() } else { \"windows \${kind}: no report\"; Get-Content -Tail 30 \"\$kind.log\" }
                if (!(Test-Path \"\$kind.txt\") -or !(Get-Content -Raw \"\$kind.txt\").StartsWith('passed')) { \$failed = 1 }
            }
            exit \$failed" || failed=1
    return $failed
}

check_linux_players()
{
    local project=$players/linux failed=0 kind
    build_players linux mono Linux64 || return 1
    for kind in development release; do
        check_library linux $kind "$project/$kind/check_Data/Plugins" libsr_unity.so libsr_unity_development.so || failed=1
    done
    on_linux "mkdir -p 'unity/$checkout/players'" &&
        rsync -a --delete "$project/development" "$project/release" "$players/check.srpack" "$players/check.ppm" "$linux:unity/$checkout/players/" &&
        on_linux "cd 'unity/$checkout/players' && failed=0
            for kind in development release; do
                rm -f \$kind.txt
                timeout 120 \$kind/check $arguments -logFile \$kind.log -report \$kind.txt > /dev/null || failed=1
                echo \"linux \$kind: \$(cat \$kind.txt 2> /dev/null || tail -n 30 \$kind.log)\"
            done
            exit \$failed" || failed=1
    return $failed
}

pids=
result=0
check_backend mono &
pids="$pids $!"
if [ -n "$remote" ]; then
    cd "$here/.."
    . unity_exporter/native/remote.sh
    for system in Windows Linux; do
        support=$(find "$unity/../../PlaybackEngines" "$unity/PlaybackEngines" -maxdepth 1 -name "${system}StandaloneSupport" 2> /dev/null)
        if [ -z "$support" ]; then
            echo "$system: skipped, as this Unity has no $system Build Support (Mono)"
            continue
        fi
        case $system in
            Windows) check_windows_players & ;;
            Linux) check_linux_players & ;;
        esac
        pids="$pids $!"
    done
fi
check_backend il2cpp || result=1
for pid in $pids; do wait $pid || result=1; done
exit $result
