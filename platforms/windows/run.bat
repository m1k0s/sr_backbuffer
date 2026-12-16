@echo off
rem Builds and runs a Windows app:
rem   platforms\windows\run.bat [debug^|release] [app] [-j N] [compiler flags...]
rem (release by default; the app is the test app, demo, by default), e.g. run.bat debug
rem -DTEST_NUKLEAR=1 or run.bat hello_2d_world. It is build.bat --run (see build.bat, which
rem takes the same arguments, CC and BUILD_DIR), which builds first, so give it the flags every
rem time: a run without them replaces a build made with them.
call "%~dp0build.bat" --run %*
exit /b %errorlevel%
