@echo off
rem Builds a Windows app:
rem   platforms\windows\build.bat [debug^|release] [app] [-j N] [--trace ^| --tracy DIR] [compiler flags...]   (/?: usage)
rem (release by default) makes platforms\windows\build\<configuration>\<app>.exe, or
rem %BUILD_DIR%\<configuration>\<app>.exe if BUILD_DIR is set (a folder on a local disk when the
rem repository is on a network or shared drive), e.g. build.bat debug -DTEST_NUKLEAR=1. The app
rem is a folder in apps\, the test app (demo, whose executable is backbuffer.exe) by default;
rem its resources\ go beside it as <app>_resources. tools\build\build.c does the work (its top
rem says how), after compiler.bat has set up CC: clang-cl (the default) or cl, MSVC's own. Needs
rem Visual Studio's C++ build tools (its Build Tools will do) with the Windows SDK and, for
rem clang-cl, its C++ Clang tools; run from anywhere, it finds them itself. CFLAGS adds flags,
rem SR_JOBS or -j sets the compiles at once.
setlocal EnableDelayedExpansion
call "%~dp0compiler.bat" || exit /b 1
call "%~dp0..\..\tools\build\bootstrap.bat" || exit /b 1
rem The arguments as they were typed, which delayed expansion would strip of any !.
setlocal DisableDelayedExpansion
"%~dp0..\..\tools\build\bin\build.exe" windows %*
exit /b %errorlevel%
