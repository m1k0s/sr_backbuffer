@echo off
rem Checks that the scenes draw what they did, on Windows, as tools/check/regression.sh does
rem elsewhere: builds the check driver (check.cpp) in each configuration (configurations.txt;
rem all of them by default) and compares its hashes with golden\<configuration>.txt; profile
rem must hash as esp32 does. It only checks: regression.sh --update writes the golden files.
rem   tools\check\regression.bat [configuration ...]
rem CC picks the compiler, clang-cl (the default) or cl, set up as build.bat does
rem (platforms\windows\compiler.bat). The builds go to %BUILD_DIR%\check if BUILD_DIR is set (a
rem folder on a local disk when the repository is on a network or shared drive), else to
rem tools\check\build\regression-windows. The configurations build and run at the same time,
rem as many as there are processors, each a copy of this script (--one) that writes its
rem output to build.log and its result to status.txt in its folder.
setlocal EnableDelayedExpansion

set "here=%~dp0"
set "here=%here:~0,-1%"
for %%i in ("%here%\..\..") do set "repo=%%~fi"
if defined BUILD_DIR (set "build=%BUILD_DIR%\check") else (set "build=%here%\build\regression-windows")
if "%~1"=="--one" goto one

call "%repo%\platforms\windows\compiler.bat" || exit /b 1

set "configurations=%*"
if not defined configurations (
    for /f "usebackq eol=# tokens=1" %%a in ("%here%\configurations.txt") do set "configurations=!configurations! %%a"
    set "configurations=!configurations:~1!"
)

rem Asserts on (no NDEBUG), and no fused multiply-adds, which would change the hashes: cl
rem contracts only under /fp:contract, clang-cl unless told not to.
set "fp="
if /i "%CC%"=="clang-cl" set "fp=/clang:-ffp-contract=off"

set "count=0"
for %%c in (!configurations!) do (
    set "known="
    for /f "usebackq eol=# tokens=1" %%a in ("%here%\configurations.txt") do if "%%a"=="%%c" set "known=1"
    if not defined known (
        echo regression.bat: unknown configuration: %%c 1>&2
        exit /b 1
    )
    if not exist "!build!\%%c" mkdir "!build!\%%c" || exit /b 1
    del /q "!build!\%%c\status.txt" 2>nul
    set /a count+=1
)

echo building and running !configurations! ^(%CC%^)
set "started=0"
for %%c in (!configurations!) do (
    call :wait_for_fewer_than %NUMBER_OF_PROCESSORS%
    start "" /b cmd /v:on /c call "%~f0" --one %%c
    set /a started+=1
)
call :wait_for_fewer_than 1

set "failed=0"
for %%c in (!configurations!) do (
    set "out=!build!\%%c"
    set /p status=<"!out!\status.txt"
    if "!status!"=="build" (
        echo %%c: doesn't build:
        type "!out!\build.log"
        set "failed=1"
    ) else if "!status!"=="run" (
        echo %%c: the check driver failed:
        type "!out!\build.log"
        set "failed=1"
    ) else (
        if /i "%%c"=="profile" (
            set "expected=!build!\esp32\hashes.txt"
            if not exist "!expected!" set "expected=!here!\golden\esp32.txt"
        ) else (
            set "expected=!here!\golden\%%c.txt"
        )
        if not exist "!expected!" (
            echo %%c: no golden file ^(run regression.sh --update^)
            set "failed=1"
        ) else (
            powershell -NoProfile -Command "$d = Compare-Object (Get-Content '!expected!') (Get-Content '!out!\hashes.txt') | Where-Object SideIndicator -eq '=>' | ForEach-Object { '  ' + (($_.InputObject -split ' ')[0..1] -join ' ') }; if ($d) { $d; exit 1 }" >"!out!\changes.txt"
            if errorlevel 1 (
                echo %%c: changed ^(setting, scene^):
                type "!out!\changes.txt"
                set "failed=1"
            ) else (
                echo %%c: unchanged
            )
        )
    )
)
exit /b !failed!

rem :wait_for_fewer_than N: waits until fewer than N of the configurations started are still
rem running (have no status.txt).
:wait_for_fewer_than
set "running=!started!"
for %%c in (!configurations!) do if exist "!build!\%%c\status.txt" set /a running-=1
if !running! lss %1 exit /b 0
ping -n 2 127.0.0.1 >nul
goto wait_for_fewer_than

rem --one CONFIGURATION: builds and runs one configuration, with the compiler set up by the
rem script that started it, and writes ok, build or run to its status.txt.
:one
set "c=%~2"
set "out=!build!\!c!"
set "defines="
for /f "usebackq eol=# tokens=1,*" %%a in ("%here%\configurations.txt") do if "%%a"=="!c!" set "defines=%%b"
call :build_and_run >"!out!\build.log" 2>&1
set "result=!errorlevel!"
set "status=ok"
if "!result!"=="1" set "status=build"
if "!result!"=="2" set "status=run"
rem Written whole and then renamed, so that the waiting script never reads half of it.
>"!out!\status.tmp" echo !status!
move /y "!out!\status.tmp" "!out!\status.txt" >nul
exit /b 0

:build_and_run
del /q "!out!\*.obj" 2>nul
set "common=/nologo /utf-8 /O2 /MT !fp! !warnings! /D_CRT_SECURE_NO_WARNINGS /I"!repo!\apps\demo" !shared! !defines!"
set "sources="
rem The demo's scenes and what they need, without the app around them (app.c): check.cpp is the app
for %%s in ("!repo!\apps\demo\*.c") do if /i not "%%~nxs"=="app.c" set "sources=!sources! "%%~s""
for %%s in ("!repo!\lib\nuklear\nuklear_backbuffer.c" "!repo!\external\Nuklear-4.13.4\demo\demo.c" "!here!\platform_host.c" "!repo!\platforms\windows\src\platform_windows.c" "!repo!\platforms\desktop\platform_files.c") do set "sources=!sources! "%%~s""
%CC% /c /std:c11 !common! /Fo"!out!\\" !sources! || exit /b 1
rem C++20 for the designated initialisers sr_3d.h's calls expand to (SR_ARGS); /wd5054: nuklear.h ors enums of different types, which C++20 deprecates
%CC% /c /std:c++20 /EHsc /wd5054 !common! /Fo"!out!\\" "!here!\check.cpp" || exit /b 1
%CC% /nologo /Fe"!out!\check.exe" "!out!\*.obj" || exit /b 1
"!out!\check.exe" --hashes >"!out!\hashes.txt" || exit /b 2
exit /b 0
