#!/bin/bash
# Checks the C# bindings in Unity: packs the package (native/package.sh), makes a scratch project that
# has it from the .tgz for Mono and one for IL2CPP, and for each runs BindingsCheck.cs in the editor, then
# builds a Development Build and a released player and runs it in them (PlayerCheck.cs). Each player must
# have the one library that is meant for it. Mono's run on both of a Mac's processors, if this one has
# Rosetta. No window opens.
#
#   unity_exporter/check_player.sh [--package FILE] [--rgb565] [--remote] [UNITY_VERSION]
#   unity_exporter/check_player.sh [--package FILE] [--rgb565] [--ios] [--android] [--web] [UNITY_VERSION]
#
# --package checks that .tgz, such as a release's, which package.sh made of this checkout, in place of one
# packed for the check. With --remote, it must have the three systems' libraries.
#
# --rgb565 checks projects that have SR_PIXEL_RGB565 among their scripting define symbols in place of those
# that don't.
#
# --remote checks Linux's editor and players too, and Windows', by the Unity of the same version on
# debian and in its Windows VM, from a package with the three systems' libraries (native/remote.sh).
#
# --ios, --android and --web check those players in place of the Mac's: IL2CPP's, a Development Build and
# a released one, with the library compiled in, and asserts only in the first. iOS's runs in a simulator
# made for it, Android's in an emulator made for it and the Web's in Chrome without a window. Each needs
# Unity's module for it, and Android's an emulator and a system image in that module's SDK: without them it
# is built and has its library, but the check fails and says how to install them.
#
# ANDROID_SERIAL in the environment names a device for Android's instead, as "adb devices" lists it. A phone
# starts unlocked, and is kept awake until the script ends.
#
# UNITY_VERSION is the oldest on this Mac that the package supports, unless given.
#
# Needs what check.sh does, which it runs first for its pack, and Unity's Mac Build Support (IL2CPP):
# --remote needs Linux's and Windows' on their machines. The projects stay in native/build/players/, with
# Unity's logs and the reports: debian's in ~/unity/<checkout>/players/, the VM's in C:\unity\<checkout>\players\.
set -e
here=$(cd "$(dirname "$0")" && pwd)
remote=
systems=
format=
package=
while [ $# -gt 0 ]; do
    case $1 in
        --package) package=${2?--package needs a file}; shift ;;
        --remote) remote=--remote ;;
        --rgb565) format=_rgb565 ;;
        --ios | --android | --web) systems="$systems ${1#--}" ;;
        *) break ;;
    esac
    shift
done
if [ -n "$package" ] && [ ! -f "$package" ]; then
    echo "check_player.sh: no file $package" >&2
    exit 2
fi
if [ -n "$remote" ] && [ -n "$systems" ]; then
    echo "check_player.sh: --remote is for the desktops' players alone" >&2
    exit 2
fi
. "$here/unity_versions.sh"
version=${1:-$(supported_versions | head -1)}
unity=/Applications/Unity/Hub/Editor/$version/Unity.app/Contents
android=/Applications/Unity/Hub/Editor/$version/PlaybackEngines/AndroidPlayer
adb=$android/SDK/platform-tools/adb
players=$here/native/build/players/$version
mkdir -p "$players"
case ${ANDROID_SERIAL:+$systems} in
    *android*)
        # The build outlasts a phone's screen timeout, and a player doesn't run behind the lock screen. The
        # first key wakes the phone but doesn't restart the timeout of one that is awake: the second does.
        while kill -0 $$; do
            "$adb" shell input keyevent KEYCODE_WAKEUP KEYCODE_SHIFT_LEFT || true
            sleep 10
        done > /dev/null 2>&1 &
        ;;
esac
KEEP=$players "$here/check.sh" $remote -v "$version" > "$players/check.log" 2>&1 || { cat "$players/check.log"; exit 1; }
if [ -n "$package" ]; then
    cp "$package" "$players/package.tgz"
else
    "$here/native/package.sh" $remote "$players/package.tgz" > /dev/null
fi
view=check$format.ppm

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

# Checks the editor and builds a project's players.
build_players() # WHAT PROJECT TARGET mono|il2cpp
{
    local what=$1 project=$2
    # From a folder that lasts, as whatever Unity starts and leaves running keeps it.
    if [ -n "$format" ] && ! grep -q SR_PIXEL_RGB565 "$project/ProjectSettings/ProjectSettings.asset" 2> /dev/null; then
        (cd ~ && "$unity/MacOS/Unity" -batchmode -projectPath "$project" -buildTarget "$3" -executeMethod PlayerCheck.Define -logFile "$project/define.log") ||
            { echo "$what: no define: $project/define.log"; return 1; }
    fi
    if ! (cd ~ && "$unity/MacOS/Unity" -batchmode -projectPath "$project" -buildTarget "$3" -executeMethod PlayerCheck.Build -backend "$4" \
        -check "$players/check.srpack" "$players/$view" 0.5 -report "$project/editor.txt" -logFile "$project/build.log"); then
        grep -E -A 3 'error|Exception' "$project/build.log" | head -20
        echo "$what: doesn't build: $project/build.log"
        return 1
    fi
    echo "$what editor: $(cat "$project/editor.txt")"
}

check_mac() # mono|il2cpp
{
    local backend=$1 project=$players/$1$format failed=0 kind app run wanted found
    make_project "$project"
    build_players "mac $backend" "$project" OSXUniversal $backend || return 1
    grep -q '^passed' "$project/editor.txt" || failed=1
    for kind in development release; do
        app=$project/$kind.app/Contents
        wanted=libsr_unity$format.dylib
        if [ $kind = development ]; then wanted=libsr_unity${format}_development.dylib; fi
        found=$(cd "$app/PlugIns" && find . -name '*sr_*' -type f -exec basename {} \;)
        if [ "$found" != $wanted ]; then echo "mac $backend $kind: has $found, not $wanted"; failed=1; fi
        for run in "" "arch -x86_64"; do
            if [ -n "$run" ] && { [ $backend = il2cpp ] || [ "$(uname -m)" != arm64 ] || ! $run /usr/bin/true 2> /dev/null; }; then continue; fi
            rm -f "$project/report.txt"
            (cd ~ && $run "$app/MacOS/"* -batchmode -nographics -logFile "$project/$kind.log" \
                -check "$players/check.srpack" "$players/$view" 0.5 -report "$project/report.txt" > /dev/null) || failed=1
            echo "mac $backend $kind: $(cat "$project/report.txt" 2> /dev/null || echo "no report: $project/$kind.log")"
        done
    done
    return $failed
}

# iOS's, Android's or the Web's, whose player takes no arguments: what they would name is in it.
check_compiled_in() # ios|android|web
{
    local system=$1 project=$players/$1$format failed=0 kind target log report
    make_project "$project"
    cp "$players/check.srpack" "$project/Assets/Resources/check_pack.bytes"
    cp "$players/$view" "$project/Assets/Resources/check_view.bytes"
    rm -rf "${project:?}"/{development,release}.{apk,log}
    case $system in ios) target=iOS ;; android) target=Android ;; web) target=WebGL ;; esac
    build_players $system "$project" $target il2cpp || return 1
    grep -q '^passed' "$project/editor.txt" || failed=1
    for kind in development release; do
        log=$project/$kind.log
        run_$system "$project" $kind "$log" || { failed=1; continue; }
        # Chrome puts where a line was logged after it.
        report=$(sed -n -e 's/", source: .*//' -e 's/^.*PlayerCheck: //p' "$log" | sed '/^end/,$d')
        echo "$system $kind: ${report:-no report: $log}"
        case $report in passed*) ;; *) failed=1 ;; esac
    done
    return $failed
}

# Whether a player's code has asserts if it should, and none if not, by the text of one of sr_3d.h's.
check_asserts() # WHAT development|release, the code its input
{
    local found=release
    if LC_ALL=C grep -a -q -F 'near >= SR_FIXED_1 / 128'; then found=development; fi
    if [ $found != "$2" ]; then echo "$1 $2: has $found's library"; return 1; fi
}

# Waits until a player has logged its report, for two minutes at most, or has ended.
wait_for_report() # LOG PROCESS
{
    local i
    for ((i = 0; i < 240; ++i)); do
        if grep -q 'PlayerCheck: end' "$1" 2> /dev/null || ! kill -0 "$2" 2> /dev/null; then return; fi
        sleep 0.5
    done
}

run_ios() # PROJECT KIND LOG
{
    local project=$1 kind=$2 log=$3 app process runtime
    if ! xcodebuild -project "$project/$kind/Unity-iPhone.xcodeproj" -scheme Unity-iPhone -configuration Release -sdk iphonesimulator \
        -destination 'generic/platform=iOS Simulator' -derivedDataPath "$project/xcode_$kind" ARCHS=arm64 CODE_SIGNING_ALLOWED=NO \
        IPHONEOS_DEPLOYMENT_TARGET=15.0 build > "$project/xcode_$kind.log" 2>&1; then    # Unity 2022.3's own, 12.0, is too old for Xcode 27.
        grep -E 'error:|Undefined|FAILED' "$project/xcode_$kind.log" | head -20
        echo "ios $kind: doesn't build: $project/xcode_$kind.log"
        return 1
    fi
    app=$(echo "$project/xcode_$kind"/Build/Products/Release-iphonesimulator/*.app)
    cat "$app/Frameworks/UnityFramework.framework/UnityFramework" | check_asserts ios $kind || return 1
    if [ -z "$simulator" ]; then
        # The newest before iOS 27, which stops an app that Xcode 27 built if it has no scenes, as Unity 2022.3's hasn't.
        runtime=$(xcrun simctl list runtimes | sed -n 's/^iOS \([0-9]*\)\..* - \(com[^ ]*\).*$/\1 \2/p' | awk '$1 < 27 { newest = $2 } END { print newest }')
        simulator=$(xcrun simctl create sr_check_player "iPhone 16" $runtime)
        trap 'xcrun simctl shutdown $simulator; xcrun simctl delete $simulator' EXIT
        xcrun simctl bootstatus "$simulator" -b > /dev/null
    fi
    xcrun simctl install "$simulator" "$app"
    xcrun simctl launch --console-pty "$simulator" com.steliaros.srcheck > "$log" 2>&1 &
    process=$!
    wait_for_report "$log" $process
    xcrun simctl terminate "$simulator" com.steliaros.srcheck 2> /dev/null || true
    wait $process || true
}

run_web() # PROJECT KIND LOG
{
    local project=$1 kind=$2 log=$3 server browser port= i
    cat "$project/$kind"/Build/*.wasm "$project/$kind"/Build/*.data | check_asserts web $kind || return 1
    python3 -u -m http.server 0 --bind 127.0.0.1 --directory "$project/$kind" > "$project/server.log" 2>&1 &
    server=$!
    for ((i = 0; i < 50; ++i)); do
        port=$(sed -n 's/^Serving HTTP on .* port \([0-9]*\).*/\1/p' "$project/server.log")
        if [ -n "$port" ]; then break; fi
        sleep 0.1
    done
    "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome" --headless=new --user-data-dir="$project/chrome" --no-first-run \
        --use-mock-keychain --enable-logging=stderr "http://127.0.0.1:$port/" > "$log" 2>&1 &
    browser=$!
    wait_for_report "$log" $browser
    kill $browser $server 2> /dev/null || true
    wait $browser $server 2> /dev/null || true
}

# Starts an emulator without a window, which goes when the script ends. Its adb server is one of its own, on
# another port and without the phones: on the usual server it would be a second device to whatever else
# uses that, which then fails unless it names one.
start_emulator() # PROJECT
{
    local project=$1 image i
    image=$(cd "$android/SDK" && find system-images -maxdepth 3 -name arm64-v8a 2> /dev/null | sort | tail -1)
    if [ ! -x "$android/SDK/emulator/emulator" ] || [ -z "$image" ]; then
        echo "android: built, not run: this Unity's Android SDK has no emulator or no system image. To install them:"
        echo "  JAVA_HOME=$android/OpenJDK $android/SDK/cmdline-tools/*/bin/sdkmanager emulator 'system-images;android-36;default;arm64-v8a'"
        return 1
    fi
    export ANDROID_ADB_SERVER_PORT=5038 ANDROID_AVD_HOME=$project/avd
    rm -rf "$ANDROID_AVD_HOME"
    mkdir -p "$ANDROID_AVD_HOME/check.avd"
    echo "path=$ANDROID_AVD_HOME/check.avd" > "$ANDROID_AVD_HOME/check.ini"
    printf '%s\n' "image.sysdir.1=$image/" abi.type=arm64-v8a hw.cpu.arch=arm64 hw.cpu.ncore=4 hw.ramSize=2048 \
        disk.dataPartition.size=2G hw.lcd.width=720 hw.lcd.height=1280 hw.lcd.density=320 hw.gpu.enabled=yes \
        > "$ANDROID_AVD_HOME/check.avd/config.ini"
    # By a name of its own, as a Unity that starts stops every process called adb from another SDK than its own.
    cp "$adb" "$project/check_adb"
    adb=$project/check_adb
    "$adb" --one-device none start-server > /dev/null 2>&1
    # Past the ports that every adb server looks for emulators on, 5554 to 5585.
    "$android/SDK/emulator/emulator" -avd check -port 5680 -no-window -no-audio -no-boot-anim -no-snapshot -no-metrics \
        > "$project/emulator.log" 2>&1 &
    emulator=$!
    trap '"$adb" -s emulator-5680 emu kill > /dev/null 2>&1 || kill $emulator; wait $emulator; "$adb" kill-server; rm -rf "$ANDROID_AVD_HOME"' EXIT
    for ((i = 0; i < 360; ++i)); do
        if [ "$("$adb" -s emulator-5680 shell getprop sys.boot_completed 2> /dev/null)" = 1 ]; then
            export ANDROID_SERIAL=emulator-5680
            "$adb" shell svc power stayon true
            # Or Android's hint about full screens takes the focus, without which Unity 6's players wait.
            "$adb" shell settings put secure immersive_mode_confirmations confirmed
            return
        fi
        if ! kill -0 $emulator 2> /dev/null; then break; fi
        sleep 0.5
    done
    echo "android: built, not run: the emulator doesn't start: $project/emulator.log"
    return 1
}

run_android() # PROJECT KIND LOG
{
    local project=$1 kind=$2 log=$3 process processor i
    for processor in arm64-v8a armeabi-v7a; do
        unzip -p "$project/$kind.apk" lib/$processor/libil2cpp.so | check_asserts "android $processor" $kind || return 1
    done
    if [ -z "$ANDROID_SERIAL" ]; then start_emulator "$project" || return 1; fi
    # It lists none for the first seconds after its server starts, and Unity may have stopped that.
    for ((i = 0; i < 20; ++i)); do
        if "$adb" get-state > /dev/null 2>&1; then break; fi
        sleep 0.5
    done
    if [ $i = 20 ]; then
        echo "android $kind: built, not run: adb doesn't find $ANDROID_SERIAL"
        return 1
    fi
    "$adb" install -r "$project/$kind.apk" > "$project/install.log" 2>&1 || { cat "$project/install.log"; return 1; }
    "$adb" logcat -c
    "$adb" logcat -v raw -s Unity AndroidRuntime DEBUG > "$log" 2>&1 &
    process=$!
    # Without --pct-syskeys 0, monkey refuses a device that has no keys of its own, as the emulator hasn't.
    if "$adb" shell monkey -p com.steliaros.srcheck -c android.intent.category.LAUNCHER --pct-syskeys 0 1 > "$project/start.log" 2>&1; then
        wait_for_report "$log" $process
    else
        cat "$project/start.log"
    fi
    kill $process 2> /dev/null || true
    wait $process 2> /dev/null || true
    "$adb" uninstall com.steliaros.srcheck > /dev/null
}

# On debian. One backend after the other, as its memory is the user's session's too.
check_linux()
{
    local backend failed=0
    for backend in mono$format il2cpp$format; do
        make_project "$players/linux-$backend"
        on_linux "mkdir -p 'unity/$checkout/players/linux-$backend'" &&
            rsync -a "$players/package.tgz" "$players/check.srpack" "$players/$view" "$linux:unity/$checkout/players/" &&
            rsync -a --delete --exclude=/Library --exclude=/ProjectSettings/ProjectSettings.asset "$players/linux-$backend/" "$linux:unity/$checkout/players/linux-$backend/" || return 1
        # From the home folder, as above.
        on_linux "players=\$HOME/'unity/$checkout/players'; project=\$players/linux-$backend; failed=0
            rm -rf \"\$project\"/Library/PackageCache/com.steliaros.*
            check=\"-batchmode -nographics -check \$players/check.srpack \$players/$view 0.5\"
            if [ -n '$format' ] && ! grep -q SR_PIXEL_RGB565 \$project/ProjectSettings/ProjectSettings.asset 2> /dev/null; then
                Unity/Hub/Editor/$version/Editor/Unity -batchmode -nographics -projectPath \$project -buildTarget Linux64 -executeMethod PlayerCheck.Define \\
                    -logFile \$project/define.log > /dev/null || { echo 'linux $backend: no define: debian:unity/$checkout/players/linux-$backend/define.log'; exit 1; }
            fi
            if ! Unity/Hub/Editor/$version/Editor/Unity \$check -report \$project/editor.txt -projectPath \$project -buildTarget Linux64 \\
                -executeMethod PlayerCheck.Build -backend ${backend%_rgb565} -logFile \$project/build.log > /dev/null; then
                grep -E -A 3 'error|Exception' \$project/build.log | head -20
                echo 'linux $backend: does not build: debian:unity/$checkout/players/linux-$backend/build.log'
                exit 1
            fi
            for kind in editor development release; do
                if [ \$kind != editor ]; then
                    timeout 120 \$project/\$kind/check \$check -logFile \$project/\$kind.log -report \$project/\$kind.txt > /dev/null ||
                        { echo \"linux $backend \$kind: exits with \$?: \$project/\$kind.log\"; failed=1; }
                    wanted=libsr_unity$format.so
                    if [ \$kind = development ]; then wanted=libsr_unity${format}_development.so; fi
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
    for backend in mono$format il2cpp$format; do
        make_project "$players/windows-$backend"
        rsync -a --delete --exclude=/Library "$players/windows-$backend" "$linux:vm/unity/$checkout/players/" || return 1
    done
    rsync -a "$players/package.tgz" "$players/check.srpack" "$players/$view" "$linux:vm/unity/$checkout/players/" || return 1
    on_windows "robocopy Z:\\unity\\$checkout\\players C:\\unity\\$checkout\\players /MIR /XD Library /XF ProjectSettings.asset /NFL /NDL /NJH /NJS /NP | Out-Null
        if (\$LASTEXITCODE -ge 8) { exit 1 }
        function Run(\$program, \$arguments, \$seconds) {
            \$run = Start-Process -FilePath \$program -ArgumentList \$arguments -PassThru
            \$null = \$run.Handle    # Or there is no ExitCode.
            if (!\$run.WaitForExit(\$seconds * 1000)) { \$run.Kill(); \$run.WaitForExit() }
            \$run.ExitCode
        }
        \$players = 'C:\\unity\\$checkout\\players'
        \$check = \"-batchmode -nographics -check \$players\\check.srpack \$players\\$view 0.5\"
        \$failed = 0
        foreach (\$backend in 'mono', 'il2cpp') {
            \$project = \"\$players\\windows-\${backend}$format\"
            Remove-Item -Recurse -Force \"\$project\\Library\\PackageCache\\com.steliaros.*\" -ErrorAction SilentlyContinue
            \$settings = \"\$project\\ProjectSettings\\ProjectSettings.asset\"
            if ('$format' -and !((Test-Path \$settings) -and (Select-String -Quiet -Path \$settings -Pattern SR_PIXEL_RGB565))) {
                \$status = Run 'C:\\Program Files\\Unity\\Hub\\Editor\\$version\\Editor\\Unity.exe' \"-batchmode -nographics -projectPath \$project -buildTarget Win64 -executeMethod PlayerCheck.Define -logFile \$project\\define.log\" 900
                if (\$status -ne 0) { \"windows \${backend}: no define: \$project\\define.log\"; \$failed = 1; continue }
            }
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
                    \$wanted = if (\$kind -eq 'development') { 'sr_unity${format}_development.dll' } else { 'sr_unity$format.dll' }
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

# One after the other here, as each takes the memory of a Unity and its compilers.
pids=
result=0
if [ -n "$systems" ]; then
    # Each in a shell of its own, for its trap.
    for system in $systems; do
        (check_compiled_in $system) || result=1
    done
    exit $result
fi
if [ -n "$remote" ]; then
    cd "$here/.."
    . unity_exporter/native/remote.sh
    check_linux &
    pids="$pids $!"
    check_windows &
    pids="$pids $!"
fi
check_mac mono || result=1
check_mac il2cpp || result=1
for pid in $pids; do wait $pid || result=1; done
exit $result
