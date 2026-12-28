@echo off
rem Checks that the scenes draw what they did, on Windows, as tools/check/regression.sh does
rem elsewhere: builds the check driver (check.c) in each configuration (configurations.txt;
rem all of them by default, but for probes with cl, which can't build it) and compares its
rem hashes with golden\<configuration>.txt; profile and probes must hash as esp32 does. The name examples stands for the examples in apps\ (examples.txt),
rem each built with examples.c in the esp32 configuration's defines, their hashes compared with
rem golden\examples.txt; checked by default too. It only checks: regression.sh --update writes
rem the golden files.
rem   tools\check\regression.bat [configuration ...]
rem CC picks the compiler, clang-cl (the default) or cl, set up as build.bat does
rem (platforms\windows\compiler.bat). tools\build's program builds them (build check), every
rem configuration's compiles at once, into %BUILD_DIR%\check if BUILD_DIR is set (a folder on a
rem local disk when the repository is on a network or shared drive), else into
rem tools\check\build\regression-windows. The drivers then run at the same time, as many as
rem there are processors, each in a copy of this script (--one) that writes its output to
rem run.log and its result to status.txt in its folder; on a CI runner (CI set, as Actions
rem does), it prints its output instead, each command it runs before it.
setlocal EnableDelayedExpansion

set "here=%~dp0"
set "here=%here:~0,-1%"
for %%i in ("%here%\..\..") do set "repo=%%~fi"
if defined BUILD_DIR (set "build=%BUILD_DIR%\check") else (set "build=%here%\build\regression-windows")
if "%~1"=="--one" goto one

call "%repo%\platforms\windows\compiler.bat" || exit /b 1
call "%repo%\tools\build\bootstrap.bat" || exit /b 1

set "configurations=%*"
if not defined configurations (
    for /f "usebackq eol=# tokens=1" %%a in ("%here%\configurations.txt") do (
        set "take=1"
        if /i "%CC%"=="cl" if /i "%%a"=="probes" set "take="
        if defined take set "configurations=!configurations! %%a"
    )
    set "configurations=!configurations:~1! examples"
)

echo building !configurations! ^(%CC%^)
"%repo%\tools\build\bin\build.exe" check !configurations! || exit /b 1

echo running !configurations!
for %%c in (!configurations!) do del /q "!build!\%%c\status.txt" 2>nul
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
    if "!status!"=="run" (
        echo %%c: the check driver failed:
        if defined CI (echo   its output is above) else (type "!out!\run.log")
        set "failed=1"
    ) else (
        set "as_esp32="
        if /i "%%c"=="profile" set "as_esp32=1"
        if /i "%%c"=="probes" set "as_esp32=1"
        if defined as_esp32 (
            set "expected=!build!\esp32\hashes.txt"
            if not exist "!expected!" set "expected=!here!\golden\esp32.txt"
        ) else (
            set "expected=!here!\golden\%%c.txt"
        )
        if not exist "!expected!" (
            echo %%c: no golden file ^(run regression.sh --update^)
            set "failed=1"
        ) else (
            rem Lines on either side alone: a scene that wasn't drawn is a change too.
            powershell -NoProfile -Command "$d = Compare-Object (Get-Content '!expected!') (Get-Content '!out!\hashes.txt') | ForEach-Object { '  ' + (($_.InputObject -split ' ')[0..1] -join ' ') } | Select-Object -Unique; if ($d) { $d; exit 1 }" >"!out!\changes.txt"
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

rem --one CONFIGURATION: runs one configuration's driver, or the examples, and writes ok or run
rem to its status.txt.
:one
set "c=%~2"
set "out=!build!\!c!"
set "what=run_driver"
if "!c!"=="examples" set "what=run_examples"
del /q "!out!\hashes.txt" 2>nul
if defined CI (call :!what!) else (call :!what! >"!out!\run.log" 2>&1)
set "status=ok"
if errorlevel 1 set "status=run"
rem Written whole and then renamed, so that the waiting script never reads half of it.
>"!out!\status.tmp" echo !status!
move /y "!out!\status.tmp" "!out!\status.txt" >nul
exit /b 0

:run_driver
set "program=!out!\check.exe"
call :run || exit /b 1
exit /b 0

rem The examples, one after another, from the repository, where they find their resources.
:run_examples
cd /d "!repo!"
for /f "usebackq eol=# tokens=1" %%e in ("!here!\examples.txt") do (
    set "program=!out!\%%e\%%e.exe"
    call :run || exit /b 1
)
exit /b 0

rem Runs program with --hashes and adds what it prints to hashes.txt. The command is printed first,
rem to stderr as set -x does, on a CI runner (CI set, as Actions does). A program that prints no
rem hashes fails whatever it exits with: Defender, which takes a new program for malware now and
rem then, kills it with an exit code of 0 and moves its file into quarantine.
:run
if defined CI 1>&2 echo(+ "!program!" --hashes
set "began=!time!"
"!program!" --hashes >"!out!\printed.txt"
set "code=!errorlevel!"
set "size=0"
for %%f in ("!out!\printed.txt") do set "size=%%~zf"
type "!out!\printed.txt" >>"!out!\hashes.txt"
if "!code!"=="0" if not "!size!"=="0" exit /b 0
1>&2 echo !program!: exit code !code!, !size! bytes of hashes, ran from !began! to !time!
if not exist "!program!" 1>&2 echo   its file is gone since it was built: Get-MpThreatDetection says whether Defender took it
exit /b 1
