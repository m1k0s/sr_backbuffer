@echo off
rem Checks that the scenes draw what they did, on Windows, as tools/check/regression.sh does
rem elsewhere: builds the check driver (check.c) in each configuration (configurations.txt;
rem all of them by default) and compares its hashes with golden\<configuration>.txt; profile
rem must hash as esp32 does. The name examples stands for the examples in apps\ (examples.txt),
rem each built with examples.c in the esp32 configuration's defines, their hashes compared with
rem golden\examples.txt; checked by default too. It only checks: regression.sh --update writes
rem the golden files.
rem   tools\check\regression.bat [configuration ...]
rem CC picks the compiler, clang-cl (the default) or cl, set up as build.bat does
rem (platforms\windows\compiler.bat). The builds go to %BUILD_DIR%\check if BUILD_DIR is set (a
rem folder on a local disk when the repository is on a network or shared drive), else to
rem tools\check\build\regression-windows. The configurations build and run at the same time,
rem as many as there are processors, each a copy of this script (--one) that writes its
rem output to build.log and its result to status.txt in its folder; on a CI runner (CI set, as
rem Actions does), it prints its output instead, each command it runs before it.
setlocal EnableDelayedExpansion

set "here=%~dp0"
set "here=%here:~0,-1%"
for %%i in ("%here%\..\..") do set "repo=%%~fi"
if defined BUILD_DIR (set "build=%BUILD_DIR%\check") else (set "build=%here%\build\regression-windows")
if "%~1"=="--one" goto one

call "%repo%\platforms\windows\compiler.bat" || exit /b 1

rem ccache before the compiler where it is on PATH, unless SR_CCACHE=0, as for the ESP32 builds
rem (platforms\esp32\ccache.py): launcher, empty without it. It caches a compile of one source,
rem so this script compiles each source on its own.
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

rem Warnings as errors: cl's list is tools\build\build.c's cl_warnings, which says why.
if /i "%CC%"=="clang-cl" (
    set "warnings=/W4 /WX"
) else (
    set "warnings=/W4 /WX /wd4100 /wd4505 /wd4244 /wd4305 /wd4310 /wd4456 /wd4457 /wd4702 /wd4116 /wd4701 /wd5287"
)

set "configurations=%*"
if not defined configurations (
    for /f "usebackq eol=# tokens=1" %%a in ("%here%\configurations.txt") do set "configurations=!configurations! %%a"
    set "configurations=!configurations:~1! examples"
)

rem Asserts on (no NDEBUG), and no fused multiply-adds, which would change the hashes: cl
rem contracts only under /fp:contract, clang-cl unless told not to. Through -Xclang, which ccache
rem takes, not /clang:, which it refuses to cache; clang's own -ffp-contract comes before it.
set "fp="
if /i "%CC%"=="clang-cl" set "fp=-Xclang -ffp-contract=off"

set "count=0"
for %%c in (!configurations!) do (
    set "known="
    if "%%c"=="examples" set "known=1"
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
        if defined CI (echo   its output is above) else (type "!out!\build.log")
        set "failed=1"
    ) else if "!status!"=="run" (
        echo %%c: the check driver failed:
        if defined CI (echo   its output is above) else (type "!out!\build.log")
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
                if "%%c"=="examples" (echo examples: changed ^(example, second^):) else (echo %%c: changed ^(setting, scene^):)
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
set "named=!c!"
if "!c!"=="examples" set "named=esp32"
for /f "usebackq eol=# tokens=1,*" %%a in ("%here%\configurations.txt") do if "%%a"=="!named!" set "defines=%%b"
if defined CI (
    if "!c!"=="examples" (call :build_and_run_examples) else (call :build_and_run)
) else (
    if "!c!"=="examples" (call :build_and_run_examples >"!out!\build.log" 2>&1) else (call :build_and_run >"!out!\build.log" 2>&1)
)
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
set "app_include="
set "sources="
rem The demo's scenes and what they need, without the app around them (app.c): check.c is the app
for %%s in ("!repo!\apps\demo\*.c") do if /i not "%%~nxs"=="app.c" set "sources=!sources! "%%~s""
call :shared_sources demo
for %%s in ("!repo!\lib\nuklear\nuklear_backbuffer.c" "!repo!\external\Nuklear-4.13.4\demo\demo.c" "!here!\platform_host.c" "!repo!\platforms\windows\src\platform_windows.c" "!repo!\platforms\desktop\platform_files.c" "!here!\check.c") do set "sources=!sources! "%%~s""
call :compile "!out!" || exit /b 1
set "command=%CC% /nologo /Fe"!out!\check.exe" "!out!\*.obj""
call :run || exit /b 1
set "command="!out!\check.exe" --hashes"
call :run >"!out!\hashes.txt" || exit /b 2
exit /b 0

rem The examples: examples.c and the platform files once, then each example with them, run from
rem the repository, where they find their resources.
:build_and_run_examples
set "common=/nologo /utf-8 /O2 /MT !fp! !warnings! /D_CRT_SECURE_NO_WARNINGS !shared! !defines!"
set "app_include="
if not exist "!out!\common" mkdir "!out!\common"
del /q "!out!\common\*.obj" 2>nul
set "sources="!here!\examples.c" "!repo!\platforms\windows\src\platform_windows.c" "!repo!\platforms\desktop\platform_desktop.c" "!repo!\platforms\desktop\platform_files.c""
call :compile "!out!\common" || exit /b 1
del /q "!out!\hashes.txt" 2>nul
cd /d "!repo!"
for /f "usebackq eol=# tokens=1" %%e in ("!here!\examples.txt") do (
    if not exist "!out!\%%e" mkdir "!out!\%%e"
    del /q "!out!\%%e\*.obj" 2>nul
    set "sources="
    for %%s in ("!repo!\apps\%%e\*.c") do set "sources=!sources! "%%~s""
    call :shared_sources %%e
    set "app_include=/I"!repo!\apps\%%e""
    call :compile "!out!\%%e" || exit /b 1
    set "command=%CC% /nologo /Fe"!out!\%%e\%%e.exe" "!out!\%%e\*.obj" "!out!\common\*.obj""
    call :run || exit /b 1
    set "command="!out!\%%e\%%e.exe" --hashes"
    call :run >>"!out!\hashes.txt" || exit /b 2
)
exit /b 0

rem Compiles each of sources on its own with common and app_include into folder %1, through
rem the launcher (ccache) if there is one.
:compile
for %%s in (!sources!) do (
    set "command=!launcher!%CC% /c /std:c11 !common! !app_include! /Fo"%~1\%%~ns.obj" "%%~s""
    call :run || exit /b 1
)
exit /b 0

rem Adds to sources the files of apps\shared that app %1's sources.txt names.
:shared_sources
if not exist "!repo!\apps\%~1\sources.txt" exit /b 0
for /f "usebackq eol=# delims=" %%f in ("!repo!\apps\%~1\sources.txt") do (
    set "line=%%f"
    if "!line:~0,12!"=="apps/shared/" set "sources=!sources! "!repo!\!line:/=\!""
)
exit /b 0

rem Runs command: printed first, to stderr as set -x does, on a CI runner (CI set, as Actions
rem does), so that a caller can redirect the command's output alone.
:run
if defined CI 1>&2 echo(+ !command!
!command!
exit /b
