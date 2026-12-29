# The part of check.sh --remote that runs on debian and in its Windows VM, on the libraries that
# native/build.sh --remote built there. check.sh, whose variables and functions it uses, sources it.
#
# Each gets a folder check/ beside its copy of the checkout, with the check, the pack and what it needs
# of Unity's assemblies, which stay on the maintainer's machines.
cd "$here/.."
. unity_exporter/native/remote.sh

mono=$contents/MonoBleedingEdge/lib/mono
windows_mono=$(dirname "$contents")/../PlaybackEngines/WindowsStandaloneSupport/Variations/win64_player_nondevelopment_mono/MonoBleedingEdge/EmbedRuntime/mono-2.0-bdwgc.dll

stage() # SYSTEM ASSEMBLIES..., into $out/SYSTEM
{
    local folder=$out/$1
    bindings_check "$1/BindingsCheck.exe" "$1" && inspector_check "$1/InspectorCheck.exe" || return 1
    shift
    cp "$out"/check.srpack "$out"/check.ppm "$contents"/Managed/UnityEngine/Unity{Engine.Core,Engine.SharedInternals,Editor.Core}Module.dll "$@" "$folder/" &&
        cp "${png:-$out/check.png}" "$folder/check.png"
}

check_linux()
{
    stage LINUX "$mono"/unityjit-linux/Facades/netstandard.dll || return 1
    rsync -a --delete "$out/LINUX/" "$linux:unity/$checkout/check/" || return 1
    # The image is made once.
    on_linux 'docker build -q -t sr-unity-mono - > /dev/null' < unity_exporter/mono.Dockerfile &&
        on_linux "cd 'unity/$checkout' && python3 -I unity_exporter/native/check.py check/check.srpack check/check.png 0.5 &&
            docker run --rm -v \"\$PWD:/checkout:ro\" -w /checkout/check -e MONO_PATH=/checkout/check sr-unity-mono sh -c '
                library=../unity_exporter/package/Runtime/Plugins/libsr_unity_development.so
                mono BindingsCheck.exe \$library check.srpack check.ppm 0.5 && mono InspectorCheck.exe \$library check.srpack'" 2>&1 | sed 's/^/Linux: /'
    return "${PIPESTATUS[0]}"
}

check_windows()
{
    stage WIN "$mono"/unityjit-win32/{mscorlib,System,System.Core}.dll "$mono"/unityjit-win32/Facades/netstandard.dll "$windows_mono" "$here/mono_host.c" || return 1
    printf '%s\r\n' '@echo off' 'setlocal EnableDelayedExpansion' 'cd /d "%~dp0"' 'set "CC=clang-cl"' 'call ..\platforms\windows\compiler.bat || exit /b 1' \
        'clang-cl /nologo /MT /D_CRT_SECURE_NO_WARNINGS mono_host.c >nul || exit /b 1' \
        'set "library=..\unity_exporter\package\Runtime\Plugins\sr_unity_development.dll"' \
        'mono_host.exe mono-2.0-bdwgc.dll . BindingsCheck.exe %library% check.srpack check.ppm 0.5 || exit /b 1' \
        'mono_host.exe mono-2.0-bdwgc.dll . InspectorCheck.exe %library% check.srpack' > "$out/WIN/check.bat"
    rsync -a --delete "$out/WIN/" "$linux:vm/unity/$checkout/check/" || return 1
    on_windows "robocopy Z:\\unity\\$checkout\\check C:\\unity\\$checkout\\check /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
        cmd /c C:\\unity\\$checkout\\check\\check.bat; exit \$LASTEXITCODE" 2>&1 | sed 's/^/Windows: /'
    return "${PIPESTATUS[0]}"
}
