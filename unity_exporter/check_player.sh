#!/bin/bash
# Checks the C# bindings in Unity: packs the package (native/package.sh), makes a scratch project that
# has it from the .tgz for Mono and one for IL2CPP, and for each runs BindingsCheck.cs in the editor, then
# builds a Development Build and a released player and runs it in them (PlayerCheck.cs). Each player must
# have the one library that is meant for it. Mono's run on both of a Mac's processors, if this one has
# Rosetta. No window opens.
#
#   unity_exporter/check_player.sh [--remote] [UNITY_VERSION]
#
# --remote checks Linux's editor and players too, and Windows', by the Unity of the same version on
# debian and in its Windows VM, from a package with the three systems' libraries (native/remote.sh).
#
# Needs what check.sh does, which it runs first for its pack, and Unity's Mac Build Support (IL2CPP):
# --remote needs Linux's and Windows' on their machines. The projects stay in native/build/players/, with
# Unity's logs and the reports: debian's in ~/unity/<checkout>/players/, the VM's in C:\unity\<checkout>\players\.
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
        echo "\"com.steliaros.sr_backbuffer.unity\": \"file:../../package.tgz\" } }"
    } > "$project/Packages/manifest.json"
    # What the last run left of the package and its players.
    rm -rf "${project:?}/Packages/packages-lock.json" "${project:?}"/Library/PackageCache/com.steliaros.*
    rm -rf "${project:?}"/{development,release}{,.app} "${project:?}/editor.txt"
}

check_mac() # mono|il2cpp
{
    local backend=$1 project=$players/$1 failed=0 kind app run wanted found
    make_project "$project"
    # From a folder that lasts, as whatever Unity starts and leaves running keeps it.
    if ! (cd ~ && "$unity/MacOS/Unity" -batchmode -projectPath "$project" -buildTarget OSXUniversal -executeMethod PlayerCheck.Build -backend $backend \
        -check "$players/check.srpack" "$players/check.ppm" 0.5 -report "$project/editor.txt" -logFile "$project/build.log"); then
        grep -E -A 3 'error|Exception' "$project/build.log" | head -20
        echo "mac $backend: doesn't build: $project/build.log"
        return 1
    fi
    echo "mac $backend editor: $(cat "$project/editor.txt")"
    grep -q '^passed' "$project/editor.txt" || failed=1
    for kind in development release; do
        app=$project/$kind.app/Contents
        wanted=libsr_unity.dylib
        if [ $kind = development ]; then wanted=libsr_unity_development.dylib; fi
        found=$(cd "$app/PlugIns" && find . -name '*sr_*' -type f -exec basename {} \;)
        if [ "$found" != $wanted ]; then echo "mac $backend $kind: has $found, not $wanted"; failed=1; fi
        for run in "" "arch -x86_64"; do
            if [ -n "$run" ] && { [ $backend = il2cpp ] || [ "$(uname -m)" != arm64 ] || ! $run /usr/bin/true 2> /dev/null; }; then continue; fi
            rm -f "$project/report.txt"
            (cd ~ && $run "$app/MacOS/"* -batchmode -nographics -logFile "$project/$kind.log" \
                -check "$players/check.srpack" "$players/check.ppm" 0.5 -report "$project/report.txt" > /dev/null) || failed=1
            echo "mac $backend $kind: $(cat "$project/report.txt" 2> /dev/null || echo "no report: $project/$kind.log")"
        done
    done
    return $failed
}

# On debian. One backend after the other, as its memory is the user's session's too.
check_linux()
{
    local backend failed=0
    for backend in mono il2cpp; do
        make_project "$players/linux-$backend"
        on_linux "mkdir -p 'unity/$checkout/players/linux-$backend'" &&
            rsync -a "$players/package.tgz" "$players/check.srpack" "$players/check.ppm" "$linux:unity/$checkout/players/" &&
            rsync -a --delete --exclude=/Library "$players/linux-$backend/" "$linux:unity/$checkout/players/linux-$backend/" || return 1
        # From the home folder, as above.
        on_linux "players=\$HOME/'unity/$checkout/players'; project=\$players/linux-$backend; failed=0
            rm -rf \"\$project\"/Library/PackageCache/com.steliaros.*
            check=\"-batchmode -nographics -check \$players/check.srpack \$players/check.ppm 0.5\"
            if ! Unity/Hub/Editor/$version/Editor/Unity \$check -report \$project/editor.txt -projectPath \$project -buildTarget Linux64 \\
                -executeMethod PlayerCheck.Build -backend $backend -logFile \$project/build.log > /dev/null; then
                grep -E -A 3 'error|Exception' \$project/build.log | head -20
                echo 'linux $backend: does not build: debian:unity/$checkout/players/linux-$backend/build.log'
                exit 1
            fi
            for kind in editor development release; do
                if [ \$kind != editor ]; then
                    timeout 120 \$project/\$kind/check \$check -logFile \$project/\$kind.log -report \$project/\$kind.txt > /dev/null ||
                        { echo \"linux $backend \$kind: exits with \$?: \$project/\$kind.log\"; failed=1; }
                    wanted=libsr_unity.so
                    if [ \$kind = development ]; then wanted=libsr_unity_development.so; fi
                    found=\$(find \$project/\$kind/check_Data/Plugins -name '*sr_*' -type f -exec basename {} \\;)
                    if [ \"\$found\" != \$wanted ]; then echo \"linux $backend \$kind: has \$found, not \$wanted\"; failed=1; fi
                fi
                echo \"linux $backend \$kind: \$(cat \$project/\$kind.txt 2> /dev/null || tail -n 30 \$project/\$kind.log)\"
                grep -q '^passed' \$project/\$kind.txt || failed=1
            done
            exit \$failed" || failed=1
    done
    return $failed
}

# In the VM. One backend after the other, as CI's runner is there too.
check_windows()
{
    local backend
    on_linux "mkdir -p 'vm/unity/$checkout/players'" || return 1
    for backend in mono il2cpp; do
        make_project "$players/windows-$backend"
        rsync -a --delete --exclude=/Library "$players/windows-$backend" "$linux:vm/unity/$checkout/players/" || return 1
    done
    rsync -a "$players/package.tgz" "$players/check.srpack" "$players/check.ppm" "$linux:vm/unity/$checkout/players/" || return 1
    on_windows "robocopy Z:\\unity\\$checkout\\players C:\\unity\\$checkout\\players /MIR /XD Library /NFL /NDL /NJH /NJS /NP | Out-Null
        if (\$LASTEXITCODE -ge 8) { exit 1 }
        function Run(\$program, \$arguments, \$seconds) {
            \$run = Start-Process -FilePath \$program -ArgumentList \$arguments -PassThru
            \$null = \$run.Handle    # Or there is no ExitCode.
            if (!\$run.WaitForExit(\$seconds * 1000)) { \$run.Kill(); \$run.WaitForExit() }
            \$run.ExitCode
        }
        \$players = 'C:\\unity\\$checkout\\players'
        \$check = \"-batchmode -nographics -check \$players\\check.srpack \$players\\check.ppm 0.5\"
        \$failed = 0
        foreach (\$backend in 'mono', 'il2cpp') {
            \$project = \"\$players\\windows-\$backend\"
            Remove-Item -Recurse -Force \"\$project\\Library\\PackageCache\\com.steliaros.*\" -ErrorAction SilentlyContinue
            \$status = Run 'C:\\Program Files\\Unity\\Hub\\Editor\\$version\\Editor\\Unity.exe' \"\$check -report \$project\\editor.txt -projectPath \$project -buildTarget Win64 -executeMethod PlayerCheck.Build -backend \$backend -logFile \$project\\build.log\" 900
            if (\$status -ne 0) {
                Select-String -Path \"\$project\\build.log\" -Pattern 'error|Exception' | Select-Object -First 20 -ExpandProperty Line
                \"windows \${backend}: does not build: \$project\\build.log\"
                \$failed = 1
                continue
            }
            foreach (\$kind in 'editor', 'development', 'release') {
                if (\$kind -ne 'editor') {
                    \$status = Run \"\$project\\\$kind\\check.exe\" \"\$check -logFile \$project\\\$kind.log -report \$project\\\$kind.txt\" 120
                    if (\$status -ne 0) { \"windows \$backend \${kind}: exits with \${status}: \$project\\\$kind.log\"; \$failed = 1 }
                    \$wanted = if (\$kind -eq 'development') { 'sr_unity_development.dll' } else { 'sr_unity.dll' }
                    \$found = (Get-ChildItem -Recurse -File \"\$project\\\$kind\\check_Data\\Plugins\" -Filter '*sr_*').Name -join ' '
                    if (\$found -ne \$wanted) { \"windows \$backend \${kind}: has \$found, not \$wanted\"; \$failed = 1 }
                }
                \$report = if (Test-Path \"\$project\\\$kind.txt\") { (Get-Content -Raw \"\$project\\\$kind.txt\").Trim() } else { 'no report' }
                \"windows \$backend \${kind}: \$report\"
                if (!\$report.StartsWith('passed')) { \$failed = 1 }
            }
        }
        exit \$failed"
}

pids=
result=0
check_mac mono &
pids="$pids $!"
if [ -n "$remote" ]; then
    cd "$here/.."
    . unity_exporter/native/remote.sh
    check_linux &
    pids="$pids $!"
    check_windows &
    pids="$pids $!"
fi
check_mac il2cpp || result=1
for pid in $pids; do wait $pid || result=1; done
exit $result
