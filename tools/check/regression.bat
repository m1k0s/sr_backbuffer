@echo off
rem Checks that the scenes draw what they did, on Windows, as tools/check/regression.sh does
rem elsewhere: builds the check driver (check.cpp) in each configuration (configurations.txt;
rem all of them by default) and compares its hashes with golden\<configuration>.txt; profile
rem must hash as esp32 does. It only checks: regression.sh --update writes the golden files.
rem   tools\check\regression.bat [configuration ...]
rem CC picks the compiler, clang-cl (the default) or cl, set up as build.bat does
rem (platforms\windows\compiler.bat). The builds go to %BUILD_DIR%\check if BUILD_DIR is set (a
rem folder on a local disk when the repository is on a network or shared drive), else to
rem tools\check\build\regression-windows.
setlocal EnableDelayedExpansion

set "here=%~dp0"
set "here=%here:~0,-1%"
for %%i in ("%here%\..\..") do set "repo=%%~fi"
call "%repo%\platforms\windows\compiler.bat" || exit /b 1

set "configurations=%*"
if not defined configurations (
    for /f "usebackq eol=# tokens=1" %%a in ("%here%\configurations.txt") do set "configurations=!configurations! %%a"
)
if defined BUILD_DIR (set "build=%BUILD_DIR%\check") else (set "build=%here%\build\regression-windows")

rem Asserts on (no NDEBUG), and no fused multiply-adds, which would change the hashes: cl
rem contracts only under /fp:contract, clang-cl unless told not to.
set "fp="
if /i "%CC%"=="clang-cl" set "fp=/clang:-ffp-contract=off"

set "failed=0"
for %%c in (!configurations!) do (
    set "defines="
    for /f "usebackq eol=# tokens=1,*" %%a in ("%here%\configurations.txt") do if "%%a"=="%%c" set "defines=%%b"
    if not defined defines (
        echo regression.bat: unknown configuration: %%c 1>&2
        exit /b 1
    )
    set "out=!build!\%%c"
    if not exist "!out!" mkdir "!out!" || exit /b 1
    del /q "!out!\*.obj" 2>nul
    echo building %%c ^(%CC%^)
    set "common=/nologo /utf-8 /O2 /MT !fp! !warnings! /D_CRT_SECURE_NO_WARNINGS !shared! !defines!"
    set "sources="
    for %%s in ("!repo!\apps\demo\*.c" "!repo!\lib\nuklear\nuklear_backbuffer.c" "!repo!\external\Nuklear-4.13.4\demo\demo.c" "!here!\platform_host.c" "!repo!\platforms\windows\src\platform_windows.c") do set "sources=!sources! "%%~s""
    %CC% /c /std:c11 !common! /Fo"!out!\\" !sources! >"!out!\build.log" || (type "!out!\build.log" & exit /b 1)
    %CC% /c /std:c++14 /EHsc !common! /Fo"!out!\\" "!here!\check.cpp" >>"!out!\build.log" || (type "!out!\build.log" & exit /b 1)
    %CC% /nologo /Fe"!out!\check.exe" "!out!\*.obj" >>"!out!\build.log" || (type "!out!\build.log" & exit /b 1)
    "!out!\check.exe" --hashes >"!out!\hashes.txt"
    if errorlevel 1 (
        echo %%c: the check driver failed ^(see above^)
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
