@echo off
rem What tools/ci.py runs, on Windows, as tools/verify.sh does elsewhere, one step after
rem another, with a line for each as it ends:
rem   tools\verify.bat [clang-cl^|cl ...]
rem For each compiler (both by default): the apps as build.yml builds them (build.bat), with
rem clang-cl the Unity package's libraries (unity_exporter\native\build.bat), then the
rem regression tests in every configuration (regression.bat). Then, when PlatformIO is installed,
rem every ESP32 env, codegen.py and the other apps on one env. Each compiler builds into its own
rem folder, as their objects don't link together: %BUILD_DIR%\verify-<compiler> if BUILD_DIR is
rem set, else build\verify-<compiler>. Each step's output goes to build\verify\<step>.log; a
rem failed step's last lines are printed at the end, and the exit status is 1 if any failed.
setlocal EnableDelayedExpansion

set "here=%~dp0"
set "here=%here:~0,-1%"
for %%i in ("%here%\..") do set "repo=%%~fi"
set "logs=%repo%\build\verify"
if defined BUILD_DIR (set "builds=%BUILD_DIR%\verify-") else (set "builds=%repo%\build\verify-")
set "apps=demo hello_2d_world hello_3d_world hello_platform orbit_camera animation_viewer animated_crate particle_fountain alien_march alien_march_3d ruin_dash procedural_worlds scene_raid pack_viewer power_test"

set "compilers=%*"
if not defined compilers set "compilers=clang-cl cl"
for %%c in (!compilers!) do if /i not "%%c"=="clang-cl" if /i not "%%c"=="cl" (
    echo usage: %~nx0 [clang-cl^|cl ...] 1>&2
    exit /b 2
)

rem PlatformIO's pio on PATH, or where its installer puts it; codegen.py runs on its Python.
set "pio="
for /f "delims=" %%p in ('where pio 2^>nul') do if not defined pio set "pio=%%p"
if not defined pio if exist "%USERPROFILE%\.platformio\penv\Scripts\pio.exe" set "pio=%USERPROFILE%\.platformio\penv\Scripts\pio.exe"
set "python=python"
if defined pio for %%i in ("!pio!") do if exist "%%~dpipython.exe" set "python=%%~dpipython.exe"

if exist "%logs%" rmdir /s /q "%logs%"
mkdir "%logs%"
cd /d "%repo%"

set "failed="
for %%c in (!compilers!) do (
    call :step apps-%%c :apps %%c
    call :step regression-%%c :regression %%c
)
if defined pio (call :step esp32 :esp32) else (echo   skipped esp32 ^(no PlatformIO^))

if defined failed (
    for %%s in (!failed!) do (
        echo.
        echo == %%s: the end of build\verify\%%s.log
        powershell -NoProfile -Command "Get-Content -Tail 20 -LiteralPath '%logs%\%%s.log'"
    )
    echo failed
    exit /b 1
)
echo all passed
exit /b 0

rem step NAME LABEL [ARGUMENT]: calls LABEL, logging to NAME's log, and prints NAME's result.
:step
set "name=%~1"
call :now start
call %2 %3 > "%logs%\!name!.log" 2>&1
set "result=!errorlevel!"
call :now end
set /a "seconds=end - start"
if "!result!"=="0" (
    echo   ok      !name! ^(!seconds! s^)
) else (
    echo   FAILED  !name! ^(!seconds! s^): build\verify\!name!.log
    set "failed=!failed! !name!"
)
exit /b 0

rem now VARIABLE: the seconds since 1970 (%%time%% depends on the locale).
:now
for /f %%t in ('powershell -NoProfile -Command "[DateTimeOffset]::Now.ToUnixTimeSeconds()"') do set "%~1=%%t"
exit /b 0

rem apps COMPILER: the test app in debug and release, the other apps as build.yml builds them
rem with COMPILER: in release with clang-cl, in debug with cl.
:apps
setlocal
set "CC=%~1"
set "BUILD_DIR=%builds%%~1"
set "examples=release"
if /i "%~1"=="cl" set "examples=debug"
call "%repo%\platforms\windows\build.bat" debug demo || exit /b 1
call "%repo%\platforms\windows\build.bat" release demo || exit /b 1
rem The recorder of the probes, which cl can't build, before the loop builds the app without it.
if /i not "%~1"=="cl" call "%repo%\platforms\windows\build.bat" release ruin_dash --trace || exit /b 1
for %%a in (%apps%) do if not "%%a"=="demo" (
    call "%repo%\platforms\windows\build.bat" %examples% %%a || exit /b 1
)
if /i not "%~1"=="cl" call "%repo%\unity_exporter\native\build.bat" || exit /b 1
exit /b 0

rem regression COMPILER: the regression tests in every configuration.
:regression
setlocal
set "CC=%~1"
set "BUILD_DIR=%builds%%~1"
call "%repo%\tools\check\regression.bat" || exit /b 1
exit /b 0

rem esp32: every env, one after another (a build edits a file in the framework's package), then
rem codegen.py, which reads the demo's build, then the other apps on one env.
:esp32
setlocal
call "%pio%" run || exit /b 1
"%python%" -I tools\check\codegen.py || exit /b 1
for %%a in (%apps%) do if not "%%a"=="demo" (
    set "SR_APP=%%a"
    call "%pio%" run -e T-Display-S3-AMOLED-touch || exit /b 1
)
exit /b 0
