@echo off
rem Builds the libraries that the Unity package loads, into the package, for Windows on x64, as
rem build.sh does on the others, which says what each is:
rem
rem   package\Native~\sr_view.dll
rem   package\Runtime\Plugins\sr_unity_development.dll and sr_unity.dll
rem   package\Runtime\Plugins\sr_unity_rgb565_development.dll and sr_unity_rgb565.dll
rem   package\Runtime\Source\sr_unity_source.h
rem
rem   unity_exporter\native\build.bat
rem
rem With clang-cl alone: cl's draw 3D 10 to 40% slower. Needs what platforms\windows\build.bat does.
rem Unlike build.sh, it doesn't make the bindings again (make_bindings.py), which takes Python: after a
rem change to a header, do that first.
setlocal EnableDelayedExpansion
set "CC=clang-cl"
for %%i in ("%~dp0..\..") do set "repo=%%~fi"
call "%repo%\platforms\windows\compiler.bat" || exit /b 1
call "%repo%\tools\build\bootstrap.bat" || exit /b 1
cd /d "%repo%"
set "native=unity_exporter/native"
set "package=unity_exporter\package"
set "implementations=apps/shared/sr_backbuffer_implementation.c apps/shared/sr_3d_scene_implementation.c apps/shared/sr_assets_implementation.c"
if not exist "%package%\Native~\" mkdir "%package%\Native~"
if not exist "%package%\Runtime\Plugins\" mkdir "%package%\Runtime\Plugins"

rem sr_3d.h's implementation is in sr_unity_3d.c for the bindings, and on its own for the live view.
set "arguments=-DSR_PIXEL_RGB565 %native%/sr_view.c apps/shared/sr_3d_implementation.c"
call :library "%package%\Native~" sr_view || exit /b 1
set "unity=-DSR_ASSETS_WRITER=1 %native%/sr_unity.c %native%/sr_unity_3d.c %native%/generated/exports.c platforms/desktop/thread_pool.c"
set "arguments=-DSR_PIXEL_XRGB8888 %unity%"
call :library "%package%\Runtime\Plugins" sr_unity_development || exit /b 1
set "arguments=-DSR_PIXEL_XRGB8888 %unity% -DNDEBUG=1"
call :library "%package%\Runtime\Plugins" sr_unity || exit /b 1
set "arguments=-DSR_PIXEL_RGB565 %unity%"
call :library "%package%\Runtime\Plugins" sr_unity_rgb565_development || exit /b 1
set "arguments=-DSR_PIXEL_RGB565 %unity% -DNDEBUG=1"
call :library "%package%\Runtime\Plugins" sr_unity_rgb565 || exit /b 1
copy /y "unity_exporter\native\plugins\Plugins.meta" "%package%\Runtime\" >nul || exit /b 1
copy /y "unity_exporter\native\plugins\*.dll.meta" "%package%\Runtime\Plugins\" >nul || exit /b 1
tools\build\bin\build.exe join --out "%package%\Runtime\Source\sr_unity_source.h" -I%native% %native%/sr_unity_source.c || exit /b 1
copy /y "unity_exporter\native\plugins\sr_unity_source.h.meta" "%package%\Runtime\Source\" >nul || exit /b 1
exit /b 0

rem library FOLDER NAME: compiles %arguments% and links them into FOLDER\NAME.dll, which exports what
rem the sources say (SR_UNITY_EXPORT).
:library
set "out=unity_exporter\native\build\%~2"
rem Only what is compiled here is linked, not what an earlier build left.
if exist "%out%" del /q "%out%\*.obj" 2>nul
tools\build\bin\build.exe objects --out "%out%" -I%native% %implementations% %arguments% || exit /b 1
clang-cl /nologo /LD /Fe"%out%\%~2.dll" "%out%\*.obj" /link /INCREMENTAL:NO >"%out%\link.log"
if errorlevel 1 (
    type "%out%\link.log" 1>&2
    exit /b 1
)
move /y "%out%\%~2.dll" "%~1\%~2.dll" >nul || exit /b 1
echo built %~1\%~2.dll
exit /b 0
