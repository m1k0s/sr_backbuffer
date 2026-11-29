@echo off
rem Builds and runs a Windows app:
rem   platforms\windows\run.bat [debug|release] [app] [compiler flags...]
rem (release by default; the app is the test app, demo, by default), e.g. run.bat debug
rem -DTEST_NUKLEAR=1 or run.bat release hello_2d_world. It always builds first (see build.bat,
rem which takes the same arguments, CC and BUILD_DIR), so give it the flags every time: a run
rem without them replaces a build made with them.
setlocal
set "configuration=%~1"
if "%configuration%"=="" set "configuration=release"
set "executable=backbuffer"
set "second=%~2"
if not "%second%"=="" if not "%second:~0,1%"=="-" if not "%second:~0,1%"=="/" if /i not "%second%"=="demo" set "executable=%second%"
call "%~dp0build.bat" %* || exit /b 1
if defined BUILD_DIR (set "out=%BUILD_DIR%\%configuration%") else (set "out=%~dp0build\%configuration%")
start "" "%out%\%executable%.exe"
