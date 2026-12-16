@echo off
rem The compiler setup build.bat and tools\check\regression.bat share, called with delayed
rem expansion on: checks CC (clang-cl, the default, or cl, MSVC's own) and sets up Visual
rem Studio's environment for it unless this is already a developer prompt. The flags each
rem compiler takes are tools\build\build.c's.

if not defined CC set "CC=clang-cl"
if /i not "%CC%"=="clang-cl" if /i not "%CC%"=="cl" (
    echo compiler.bat: CC must be clang-cl or cl, not %CC% 1>&2
    exit /b 1
)

rem Visual Studio's environment (the compilers, the SDK's headers and libraries), unless this
rem is already a developer prompt.
if not defined VCToolsInstallDir (
    set "vswhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
    if not exist "!vswhere!" (
        echo compiler.bat: Visual Studio's C++ build tools aren't installed 1>&2
        exit /b 1
    )
    set "vs="
    for /f "usebackq delims=" %%i in (`"!vswhere!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "vs=%%i"
    if not defined vs (
        echo compiler.bat: Visual Studio's C++ build tools aren't installed 1>&2
        exit /b 1
    )
    call "!vs!\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
)

rem Visual Studio's own clang-cl (its C++ Clang tools) ahead of any other on PATH: its STL
rem refuses a clang older than the one it ships with (STL1000), and a standalone LLVM, as on
rem GitHub's runners, can be.
if /i "%CC%"=="clang-cl" if exist "%VCINSTALLDIR%Tools\Llvm\x64\bin\clang-cl.exe" set "PATH=%VCINSTALLDIR%Tools\Llvm\x64\bin;%PATH%"

exit /b 0
