@echo off
rem The compiler setup build.bat and tools\check\regression.bat share, called with repo set
rem and delayed expansion on: checks CC (clang-cl, the default, or cl, MSVC's own), sets up
rem Visual Studio's environment unless this is already a developer prompt, and sets shared
rem (platforms\desktop\build_flags.txt's flags for CC), warnings, cxx_standard and launcher.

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

rem ccache before the compiler where it is on PATH, unless SR_CCACHE=0, as for the ESP32 builds
rem (platforms\esp32\ccache.py): launcher, empty without it. It caches a compile of one source,
rem so the scripts compile each source on its own.
set "launcher="
if not "%SR_CCACHE%"=="0" for /f "delims=" %%c in ('where ccache.exe 2^>nul') do if not defined launcher set "launcher="%%c" "

rem The flags the desktops share: -I lines for every compiler, the rest for clang-cl alone.
set "shared="
for /f "usebackq eol=# delims=" %%f in ("%repo%\platforms\desktop\build_flags.txt") do (
    set "flag=%%f"
    if "!flag:~0,2!"=="-I" (
        set "shared=!shared! /I"!repo!\!flag:~2!""
    ) else if /i "%CC%"=="clang-cl" (
        set "shared=!shared! !flag!"
    )
)

rem Warnings as errors, as on the other platforms. clang-cl's /W4 is clang's -Wall -Wextra
rem (its /Wall is -Weverything), less what the Linux build leaves out too. cl's /W4 also
rem warns of what GCC's -Wall -Wextra doesn't, which the code isn't written to: narrowing
rem conversions (4244, 4305, 4310), shadowing (4456, 4457), unreachable code (4702), and in
rem Nuklear, which isn't ours to change, 4116, 4701 and 5287. Unused parameters and functions
rem (4100, 4505) are left out as on Linux.
if /i "%CC%"=="clang-cl" (
    set "warnings=/W4 /WX"
    set "cxx_standard=/std:c++14"
) else (
    set "warnings=/W4 /WX /wd4100 /wd4505 /wd4244 /wd4305 /wd4310 /wd4456 /wd4457 /wd4702 /wd4116 /wd4701 /wd5287"
    set "cxx_standard=/std:c++20"
)
exit /b 0
