@echo off
rem Builds and runs the Windows app:
rem   platforms\windows\run.bat [debug|release] [compiler flags...]
rem (release by default), e.g. run.bat debug -DTEST_NUKLEAR=1. It always builds first (see
rem build.bat, which takes the same arguments, CC and BUILD_DIR), so give it the flags every
rem time: a run without them replaces a build made with them.
setlocal
set "configuration=%~1"
if "%configuration%"=="" set "configuration=release"
call "%~dp0build.bat" %* || exit /b 1
if defined BUILD_DIR (set "out=%BUILD_DIR%\%configuration%") else (set "out=%~dp0build\%configuration%")
start "" "%out%\backbuffer.exe"
