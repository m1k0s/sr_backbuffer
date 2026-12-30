# For the scripts here that take --remote, run on a Mac: this working tree's libraries for Linux and
# Windows, built on debian and in its Windows VM (tools/ci/AGENTS.md), as tools/verify.sh --remote
# builds the apps. Sourced from the repository's root, not run.
#
# Each checkout has folders of its own there: ~/unity/<checkout> and ~/vm/unity/<checkout> on debian,
# the latter the VM's Z:\unity\<checkout>, and C:\unity\<checkout> in the VM. VERIFY_LINUX and
# VERIFY_WINDOWS name other machines.
checkout=$(basename "$PWD")
linux=${VERIFY_LINUX:-debian.local}
windows=${VERIFY_WINDOWS:-$USER@192.168.122.60}

on_linux() # COMMAND
{
    ssh -o BatchMode=yes -o LogLevel=ERROR "$linux" "$1"
}

on_windows() # COMMAND, PowerShell's
{
    ssh -o BatchMode=yes -o LogLevel=ERROR -J "$linux" "$windows" "$1"
}

# Copies files from this checkout, by their paths in it, to ~/FOLDER/<checkout> on debian.
remote_copy() # FOLDER PATH...
{
    local folder=$1
    shift
    on_linux "mkdir -p '$folder/$checkout'"
    # Not what is built, there or here, but for tools/build, the build program, whose bin/ each keeps.
    rsync -aR --delete --exclude=/tools/build/bin/ --include=/tools/build/ --exclude=build/ --exclude=.DS_Store \
        --exclude=/unity_exporter/package/Runtime/Plugins/ --exclude=/unity_exporter/package/Runtime/Plugins.meta \
        "$@" "$linux:$folder/$checkout/"
}

# What build.sh and build.bat read.
remote_sources="lib apps/shared apps/content platforms tools/build unity_exporter/native unity_exporter/package/Runtime unity_exporter/package/package.json"

remote_build_linux()
{
    remote_copy unity $remote_sources &&
        on_linux "cd 'unity/$checkout' && unity_exporter/native/build.sh" &&
        rsync -aR "$linux:unity/$checkout/./unity_exporter/package/Native~/*.so" "$linux:unity/$checkout/./unity_exporter/package/Runtime/Plugins/*.so*" .
}

# The VM builds from a copy on its own disk, which reads faster than Z:.
remote_build_windows()
{
    remote_copy vm/unity $remote_sources &&
        on_windows "robocopy Z:\\unity\\$checkout C:\\unity\\$checkout /MIR /XD build bin package players /NFL /NDL /NJH /NJS /NP | Out-Null; if (\$LASTEXITCODE -ge 8) { exit 1 }
            robocopy Z:\\unity\\$checkout\\tools\\build C:\\unity\\$checkout\\tools\\build /NFL /NDL /NJH /NJS /NP | Out-Null; if (\$LASTEXITCODE -ge 8) { exit 1 }
            cmd /c C:\\unity\\$checkout\\unity_exporter\\native\\build.bat; if (\$LASTEXITCODE -ne 0) { exit 1 }
            robocopy C:\\unity\\$checkout\\unity_exporter\\package Z:\\unity\\$checkout\\unity_exporter\\package /E /NFL /NDL /NJH /NJS /NP | Out-Null; if (\$LASTEXITCODE -ge 8) { exit 1 }; exit 0" &&
        rsync -aR "$linux:vm/unity/$checkout/./unity_exporter/package/Native~/*.dll" "$linux:vm/unity/$checkout/./unity_exporter/package/Runtime/Plugins/*.dll*" .
}

remote_build()
{
    local pid failed=0 pids=
    remote_build_linux > unity_exporter/native/build/linux.log 2>&1 &
    pids=$!
    remote_build_windows > unity_exporter/native/build/windows.log 2>&1 &
    pids="$pids $!"
    for pid in $pids; do wait $pid || failed=1; done
    if [ $failed = 1 ]; then
        tail -n 25 unity_exporter/native/build/linux.log unity_exporter/native/build/windows.log >&2
        echo "remote.sh: not built: unity_exporter/native/build/linux.log or windows.log" >&2
    fi
    return $failed
}
