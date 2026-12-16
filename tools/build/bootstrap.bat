@echo off
rem Compiles the build program, tools\build\build.c, into tools\build\bin\build.exe if it isn't
rem there, with MSVC's cl in the environment platforms\windows\compiler.bat sets up; once there,
rem it rebuilds itself when build.c changes. The flags are build.c's SELF_COMPILER and
rem SELF_FLAGS: change both together. The new program is moved into place, so builds started
rem together don't see half of one; if another got there first, its program stays.
setlocal
set "here=%~dp0"
set "here=%here:~0,-1%"
if exist "%here%\bin\build.exe" exit /b 0
if not exist "%here%\bin\" mkdir "%here%\bin" 2>nul
set "fresh=%here%\bin\build.%CC%.%RANDOM%"
cl /nologo /std:c11 /O2 /W4 /WX /Fo"%fresh%.obj" /Fe"%fresh%.exe" "%here%\build.c" >"%fresh%.log"
if errorlevel 1 (
    type "%fresh%.log" 1>&2
    del /q "%fresh%.*" 2>nul
    exit /b 1
)
move /y "%fresh%.exe" "%here%\bin\build.exe" >nul 2>&1
del /q "%fresh%.*" 2>nul
if not exist "%here%\bin\build.exe" exit /b 1
exit /b 0
