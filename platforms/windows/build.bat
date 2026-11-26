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

call "%here%\compiler.bat" || exit /b 1

rem The pixel format the backbuffer is in, unless CFLAGS picks one: 565, as on the boards.
set "pixel=/DSR_PIXEL_565"
echo !CFLAGS! | findstr /c:"SR_PIXEL_" >nul && set "pixel="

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
