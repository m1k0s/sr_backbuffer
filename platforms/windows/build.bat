@echo off
rem Builds the Windows app:
rem   platforms\windows\build.bat [debug^|release] [compiler flags...]
rem (release by default) makes platforms\windows\build\<configuration>\backbuffer.exe, or
rem %BUILD_DIR%\<configuration>\backbuffer.exe if BUILD_DIR is set (a folder on a local disk
rem when the repository is on a network or shared drive). Flags after the configuration
rem (defines, say: -DTEST_NUKLEAR=1 -DSR_PIXEL_888) are added to CFLAGS, which can also be set
rem in the environment; anything else is an error. CC picks the compiler: clang-cl (the
rem default) or cl, MSVC's own. Needs Visual Studio's C++ build tools (its Build Tools will
rem do) with the Windows SDK and, for clang-cl, its C++ Clang tools; run from anywhere, it
rem finds them itself. Every build compiles every source, so a build with other flags
rem replaces the last.
setlocal EnableDelayedExpansion

set "usage=usage: %~nx0 [debug|release] [compiler flags, e.g. -DTEST_NUKLEAR=1 ...]"
set "here=%~dp0"
set "here=%here:~0,-1%"
for %%i in ("%here%\..\..") do set "repo=%%~fi"

set "configuration=%~1"
if "%configuration%"=="" set "configuration=release"
if /i "%configuration%"=="debug" (
    set "configuration=debug"
    set "optimise=/Od /Zi /MTd /DDEBUG=1"
    set "link_flags=/DEBUG"
) else if /i "%configuration%"=="release" (
    set "configuration=release"
    set "optimise=/O2 /MT /DNDEBUG=1"
    set "link_flags="
) else (
    echo !usage! 1>&2
    exit /b 1
)

rem The flags after the configuration, as they were typed: %%2 and on would split -DX=1 at
rem the =. Each must start with - or /.
set "rest="
for /f "tokens=1,*" %%a in ("%*") do set "rest=%%b"
:flags
if not defined rest goto flags_done
for /f "tokens=1,*" %%a in ("!rest!") do (
    set "flag=%%a"
    set "rest=%%b"
)
if not "!flag:~0,1!"=="-" if not "!flag:~0,1!"=="/" (
    echo %~nx0: not a compiler flag: !flag! 1>&2
    echo !usage! 1>&2
    exit /b 1
)
set "CFLAGS=!CFLAGS! !flag!"
goto flags
:flags_done

if not defined CC set "CC=clang-cl"
if /i not "%CC%"=="clang-cl" if /i not "%CC%"=="cl" (
    echo %~nx0: CC must be clang-cl or cl, not %CC% 1>&2
    exit /b 1
)

rem Visual Studio's environment (the compilers, the SDK's headers and libraries), unless this
rem is already a developer prompt.
if not defined VCToolsInstallDir (
    set "vswhere=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
    if not exist "!vswhere!" (
        echo %~nx0: Visual Studio's C++ build tools aren't installed 1>&2
        exit /b 1
    )
    set "vs="
    for /f "usebackq delims=" %%i in (`"!vswhere!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "vs=%%i"
    if not defined vs (
        echo %~nx0: Visual Studio's C++ build tools aren't installed 1>&2
        exit /b 1
    )
    call "!vs!\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
)

rem The pixel format the backbuffer is in, unless CFLAGS picks one: 565, as on the boards.
set "pixel=/DSR_PIXEL_565"
echo !CFLAGS! | findstr /c:"SR_PIXEL_" >nul && set "pixel="

rem Warnings as errors, as on the other platforms. clang-cl's /W4 is clang's -Wall -Wextra
rem (its /Wall is -Weverything), less what the Linux build leaves out too. cl's /W4 also
rem warns of what GCC's -Wall -Wextra doesn't, which the code isn't written to: narrowing
rem conversions (4244, 4305, 4310), shadowing (4456, 4457), unreachable code (4702), and in
rem Nuklear, which isn't ours to change, 4116, 4701 and 5287. Unused parameters and functions
rem (4100, 4505) are left out as on Linux.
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
if /i "%CC%"=="clang-cl" (
    set "warnings=/W4 /WX"
    set "cxx_standard=/std:c++14"
) else (
    set "warnings=/W4 /WX /wd4100 /wd4505 /wd4244 /wd4305 /wd4310 /wd4456 /wd4457 /wd4702 /wd4116 /wd4701 /wd5287"
    set "cxx_standard=/std:c++20"
)

if defined BUILD_DIR (set "out=%BUILD_DIR%\%configuration%") else (set "out=%here%\build\%configuration%")
if not exist "%out%" mkdir "%out%" || exit /b 1
del /q "%out%\*.obj" 2>nul

set "common=/nologo /utf-8 !optimise! !pixel! !warnings! /D_CRT_SECURE_NO_WARNINGS !shared! /I"%here%\src" !CFLAGS!"
set "sources="
for %%s in ("%repo%\apps\demo\*.c" "%repo%\lib\nuklear\nuklear_backbuffer.c" "%repo%\external\Nuklear-4.13.4\demo\demo.c" "%repo%\platforms\desktop\platform_desktop.c" "%here%\src\*.c") do set "sources=!sources! "%%~s""

%CC% /c /std:c11 !common! /Fo"%out%\\" /Fd"%out%\\" !sources! || exit /b 1
%CC% /c !cxx_standard! /EHsc !common! /Fo"%out%\\" /Fd"%out%\\" "%repo%\apps\demo\app.cpp" || exit /b 1
rem The icon (assets\backbuffer.rc), by the Windows SDK's resource compiler.
rc /nologo /fo "%out%\backbuffer.res" "%here%\assets\backbuffer.rc" || exit /b 1
rem A windowed program that still starts at main() (see main_windows.c).
%CC% /nologo /Fe"%out%\backbuffer.exe" "%out%\*.obj" "%out%\backbuffer.res" user32.lib gdi32.lib dwmapi.lib /link /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup !link_flags! || exit /b 1
echo built %out%\backbuffer.exe (%CC%)
