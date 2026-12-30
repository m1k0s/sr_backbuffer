# The part of check.sh --remote that runs on debian and in its Windows VM, on the libraries that
# native/build.sh --remote built there. check.sh, whose variables and functions it uses, sources it.
#
# Each gets a folder check/ beside its copy of the checkout, with the check, the pack and what it needs
# of Unity's assemblies, which stay on the maintainer's machines.
cd "$here/.."
. unity_exporter/native/remote.sh

# Unity's class libraries for the Mono of a Windows player, and where debian's Unity has its own Mono.
mono=$scripting/MonoBleedingEdge/lib/mono
linux_mono="\$HOME/Unity/Hub/Editor/$version/Editor/Data/MonoBleedingEdge/bin/mono"
windows_mono=$editors/$version/PlaybackEngines/WindowsStandaloneSupport/Variations/win64_player_nondevelopment_mono/MonoBleedingEdge/EmbedRuntime/mono-2.0-bdwgc.dll

stage() # SYSTEM ASSEMBLIES..., into $out/SYSTEM, whose rgb565/ has the checks in that format
{
    local folder=$out/$1
    bindings_check "$1/BindingsCheck.exe" "$1" && inspector_check "$1/InspectorCheck.exe" &&
        bindings_check "$1/rgb565/BindingsCheck.exe" "$1" SR_PIXEL_RGB565 && inspector_check "$1/rgb565/InspectorCheck.exe" || return 1
    shift
    # All of Unity's modules, as which ones the core needs differs by version, with their times (-p), by
    # which rsync and robocopy skip those that are there.
    cp -p "$scripting"/Managed/UnityEngine/*.dll "$@" "$folder/" &&
        cp "$out"/check.srpack "$out"/check{,_rgb565}.ppm "$folder/" &&
        cp "${png:-$out/check.png}" "$folder/check.png"
}

check_linux()
{
    stage LINUX || return 1
    rsync -a --delete "$out/LINUX/" "$linux:unity/$checkout/check/" || return 1
    on_linux "cd 'unity/$checkout/check' && python3 -I ../unity_exporter/native/check.py check.srpack check.png 0.5 &&
        library=../unity_exporter/package/Runtime/Plugins/libsr_unity && export MONO_PATH=. &&
        $linux_mono BindingsCheck.exe \${library}_development.so check.srpack check.ppm 0.5 && $linux_mono InspectorCheck.exe \${library}_development.so check.srpack &&
        $linux_mono rgb565/BindingsCheck.exe \${library}_rgb565_development.so check.srpack check_rgb565.ppm 0.5 &&
        $linux_mono rgb565/InspectorCheck.exe \${library}_rgb565_development.so check.srpack" 2>&1 | sed 's/^/Linux: /'
    return "${PIPESTATUS[0]}"
}

check_windows()
{
    stage WIN "$mono"/unityjit-win32/{mscorlib,System,System.Core}.dll "$mono"/unityjit-win32/Facades/netstandard.dll "$windows_mono" "$here/mono_host.c" || return 1
    printf '%s\r\n' '@echo off' 'setlocal EnableDelayedExpansion' 'cd /d "%~dp0"' 'set "CC=clang-cl"' 'call ..\platforms\windows\compiler.bat || exit /b 1' \
        'clang-cl /nologo /MT /D_CRT_SECURE_NO_WARNINGS mono_host.c >nul || exit /b 1' \
        'set "library=..\unity_exporter\package\Runtime\Plugins\sr_unity"' \
        'mono_host.exe mono-2.0-bdwgc.dll . BindingsCheck.exe %library%_development.dll check.srpack check.ppm 0.5 || exit /b 1' \
        'mono_host.exe mono-2.0-bdwgc.dll . InspectorCheck.exe %library%_development.dll check.srpack || exit /b 1' \
        'mono_host.exe mono-2.0-bdwgc.dll . rgb565\BindingsCheck.exe %library%_rgb565_development.dll check.srpack check_rgb565.ppm 0.5 || exit /b 1' \
        'mono_host.exe mono-2.0-bdwgc.dll . rgb565\InspectorCheck.exe %library%_rgb565_development.dll check.srpack' > "$out/WIN/check.bat"
    rsync -a --delete "$out/WIN/" "$linux:vm/unity/$checkout/check/" || return 1
    on_windows "robocopy Z:\\unity\\$checkout\\check C:\\unity\\$checkout\\check /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
        cmd /c C:\\unity\\$checkout\\check\\check.bat; exit \$LASTEXITCODE" 2>&1 | sed 's/^/Windows: /'
    return "${PIPESTATUS[0]}"
}
