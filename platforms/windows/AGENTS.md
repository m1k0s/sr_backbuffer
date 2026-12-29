# platforms/windows

`src/main_windows.c` (Win32 and GDI alone) describes itself at its top; `src/platform_windows.c`
has the clock, memory and file calls. `build.bat [debug|release] [app] [-j N] [flags]` and
`tools\check\regression.bat` set up the compiler with `compiler.bat`, which finds Visual Studio
itself (`vswhere`, `vcvars64.bat`); `build.bat` then runs `tools/build/build.c`, which holds
the flags. `CC=cl` builds with MSVC's cl instead of clang-cl, and `BUILD_DIR` moves the output:
give each compiler its own, as their objects don't link together.

- Batch files are CRLF (`.gitattributes`): cmd mislocates labels in LF ones. Set variables as
  `set "X=value"`: `set X=value && ...` keeps the space before the `&&`.
- cl's `/W4` warns of things the code isn't written to (narrowing, shadowing, unreachable code,
  some of Nuklear): `build.c`'s `cl_warnings` turns those off, and `regression.bat` repeats it.
  clang-cl takes `/W4` (`-Wall -Wextra`) and the Mac's warnings; its `-Wall` is `-Weverything`.
- cl alone rejects two things that the other compilers take: `memset` or `memcpy` on an array of
  pointers to `const` (C4090: clear it in a loop), and a `const` with no initialiser, even a
  `static` one meant to be zeros (write them: `= { 0, 0, 0 }`).
- Windows is LLP64: `long` is 32 bits. MSVC's intrinsics aren't constant expressions: a
  shim used in static data (`SR_BSWAP16`, through `sr_pixel`) can't be one.
- `<exe> --snap FILE.png [--snap-frame N]`, built with `-DREPORT_SNAPSHOT=1`, writes a frame and
  quits (`platform_desktop.h`); `--record FILE [--record-seconds N]` a video's frames;
  `--script FILE` (`-` for stdin) gives it input and snaps as often as asked. Add
  `--snap-size WxH` when comparing frames: the monitor's DPI sets the size of an app that
  follows the window.
- PowerShell doesn't wait for a windowed program: pipe the app's output on (`| Out-Host`), or its
  snaps aren't written yet when the next command runs. cmd's batch files do wait.

## Maintainer's setup

With the local CI: `tools/ci.py` builds and tests it in a Windows 11 VM (`win11`, libvirt) on
`debian.local`, whose jobs keep no executables.

- To run the app there, rsync the tree into a folder of your own under
  debian's `~/vm` (the VM's `Z:`), never one another session may be using, and never
  `rsync --delete` into a folder you didn't create; build over ssh (`ssh -J debian.local
  <user>@192.168.122.60`, PowerShell, elevated) with `BUILD_DIR` on `C:`, a folder of your own
  too: objects and PDBs are slow on the share. A build that can't read a source that
  is there (`Error performing inpage operation`, C1084 `Invalid argument`) is the share failing:
  `robocopy` the sources to `C:` and build those. A `cmd` line nested in PowerShell over ssh loses
  its quoting: write it to a `.bat` in your folder and run that. Reach the VM from the Mac through that jump,
  never from a shell on debian, which fails host key verification: a script that also needs
  debian's `virsh` runs on the Mac and calls each over ssh.
- `--script`, `-` too, runs from the ssh session as it is, its window unseen. To see a window,
  run the app as a scheduled task on the desktop
  (`schtasks /create /f /it /tn <name> /tr "cmd /c <exe> > C:\build\run.log 2>&1" /sc once /st
  23:59`, then `/run`), read its log from that file, and delete the task after: the app outlives
  the task, so `taskkill /f /im <exe>` it too, or it locks the next link. The screen itself is
  `virsh -c qemu:///system screenshot win11` on debian. A Remote Desktop session locks the
  VM's own screen, so screenshots then show the lock screen.
