@echo off
rem Builds a Windows app:
rem   platforms\windows\build.bat [debug^|release] [app] [compiler flags...]
rem (release by default) makes platforms\windows\build\<configuration>\<app>.exe, or
rem %BUILD_DIR%\<configuration>\<app>.exe if BUILD_DIR is set (a folder on a local disk when the
rem repository is on a network or shared drive). The app is a folder in apps\, the test app
rem (demo, whose executable is backbuffer.exe) by default; it builds from its own .c and .cpp
rem files and those its sources.txt names, and its resources\ folder, if it has one, is copied
rem to <app>_resources beside it. Flags after them (defines, say: -DTEST_NUKLEAR=1
rem -DSR_PIXEL_XRGB8888) are added to CFLAGS, which can also be set in the environment; anything
rem else is an error. CC picks the compiler: clang-cl (the default) or cl, MSVC's own. Needs
rem Visual Studio's C++ build tools (its Build Tools will do) with the Windows SDK and, for
rem clang-cl, its C++ Clang tools; run from anywhere, it finds them itself. It compiles
rem through ccache where that is on PATH (SR_CCACHE=0 turns it off). Every build
rem compiles every source, so a build with other flags replaces the last. Quiet but for errors,
rem except on a CI runner (CI set, as Actions does), where it prints each command it runs.
setlocal EnableDelayedExpansion

set "usage=usage: %~nx0 [debug|release] [app] [compiler flags, e.g. -DTEST_NUKLEAR=1 ...]"
set "here=%~dp0"
set "here=%here:~0,-1%"
for %%i in ("%here%\..\..") do set "repo=%%~fi"

set "configuration=%~1"
if "%configuration%"=="" set "configuration=release"
if /i "%configuration%"=="debug" (
    set "configuration=debug"
    rem Debug information in each object (/Z7), not a PDB the compiles share, which ccache can't
    rem cache; the link still writes the executable's PDB.
    set "optimise=/Od /Z7 /MTd /DDEBUG=1"
    set "link_flags=/DEBUG"
) else if /i "%configuration%"=="release" (
    set "configuration=release"
    set "optimise=/O2 /MT /DNDEBUG=1"
    set "link_flags="
) else (
    echo !usage! 1>&2
    exit /b 1
)

rem The app and the flags after the configuration, as they were typed: %%2 and on would split
rem -DX=1 at the =. The first can be the app; each flag must start with - or /.
set "app=demo"
set "first=1"
set "rest="
for /f "tokens=1,*" %%a in ("%*") do set "rest=%%b"
:flags
if not defined rest goto flags_done
for /f "tokens=1,*" %%a in ("!rest!") do (
    set "flag=%%a"
    set "rest=%%b"
)
if not "!flag:~0,1!"=="-" if not "!flag:~0,1!"=="/" (
    if defined first (
        set "app=!flag!"
        set "first="
        goto flags
    )
    echo %~nx0: not a compiler flag: !flag! 1>&2
    echo !usage! 1>&2
    exit /b 1
)
set "first="
set "CFLAGS=!CFLAGS! !flag!"
goto flags
:flags_done
if not exist "%repo%\apps\!app!\" (
    echo %~nx0: no app in apps\!app! 1>&2
    echo !usage! 1>&2
    exit /b 1
)
set "executable=!app!"
if "!app!"=="demo" set "executable=backbuffer"

call "%here%\compiler.bat" || exit /b 1

rem The pixel format the backbuffer is in, unless CFLAGS picks one: 565, as on the boards.
set "pixel=/DSR_PIXEL_RGB565"
echo !CFLAGS! | findstr /c:"SR_PIXEL_" >nul && set "pixel="

if defined BUILD_DIR (set "out=%BUILD_DIR%\%configuration%") else (set "out=%here%\build\%configuration%")
set "objects=!out!\obj\!app!"
set "command=mkdir "!objects!""
if not exist "!objects!" call :run || exit /b 1
set "command=del /q "!objects!\*.obj""
if exist "!objects!\*.obj" call :run || exit /b 1

set "common=/nologo /utf-8 !optimise! !pixel! !warnings! /D_CRT_SECURE_NO_WARNINGS /I"!repo!\apps\!app!" !shared! /I"%here%\src" !CFLAGS!"
set "sources="
for %%s in ("!repo!\apps\!app!\*.c" "%repo%\platforms\desktop\*.c" "%here%\src\*.c") do set "sources=!sources! "%%~s""
set "cxx_sources="
for %%s in ("!repo!\apps\!app!\*.cpp") do set "cxx_sources=!cxx_sources! "%%~s""
if exist "!repo!\apps\!app!\sources.txt" for /f "usebackq eol=# delims=" %%f in ("!repo!\apps\!app!\sources.txt") do (
    set "source=%%f"
    if /i "!source:~-4!"==".cpp" (set "cxx_sources=!cxx_sources! "!repo!\!source:/=\!"") else (set "sources=!sources! "!repo!\!source:/=\!"")
)

rem Each source on its own, through compiler.bat's launcher (ccache) if it found one.
for %%s in (!sources!) do (
    set "command=!launcher!%CC% /c /std:c11 !common! /Fo"!objects!\%%~ns.obj" "%%~s""
    call :run || exit /b 1
)
for %%s in (!cxx_sources!) do (
    set "command=!launcher!%CC% /c !cxx_standard! /EHsc !common! /Fo"!objects!\%%~ns.obj" "%%~s""
    call :run || exit /b 1
)
rem The icon (assets\backbuffer.rc), by the Windows SDK's resource compiler.
set "command=rc /nologo /fo "!objects!\backbuffer.res" "%here%\assets\backbuffer.rc""
call :run || exit /b 1
rem A windowed program that still starts at main() (see main_windows.c).
set "command=%CC% /nologo /Fe"!out!\!executable!.exe" "!objects!\*.obj" "!objects!\backbuffer.res" user32.lib gdi32.lib dwmapi.lib /link /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup !link_flags!"
call :run || exit /b 1
rem The app's resources (PLATFORM_FILES_RESOURCES) beside it, named by it: every app is built here.
set "command=rmdir /s /q "!out!\!executable!_resources""
if exist "!out!\!executable!_resources\" call :run || exit /b 1
set "command=xcopy /e /i /q /y "!repo!\apps\!app!\resources" "!out!\!executable!_resources""
if exist "!repo!\apps\!app!\resources\" call :run >nul || exit /b 1
echo built !out!\!executable!.exe (%CC%)
exit /b 0

rem Runs command: printed first, to stderr as set -x does, on a CI runner (CI set, as Actions
rem does), so that a caller can redirect the command's output alone.
:run
if defined CI 1>&2 echo(+ !command!
!command!
exit /b
