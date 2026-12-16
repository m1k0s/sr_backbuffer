# tools/build

`build.c` is the desktops' build program (its top says what it does; the design and the steps
still to come are in `TODO_build.md`). The platforms' `build.sh` run `bootstrap.sh` (`build.bat`
`bootstrap.bat`, with cl), which compiles it into `bin/` (gitignored) once; after that it
rebuilds itself when `build.c` is newer. Its POSIX and Win32 parts are side by side under
`#if defined(_WIN32)`; each platform compiles only its own builder.

- It includes nothing from `lib/` or `platforms/` and reads only the lists (`sources.txt`,
  `platforms/desktop/build_flags.txt`): a change that breaks the code it builds mustn't break
  the tool that rebuilds it. No Python and no third-party build tool.
- `bootstrap.sh` and `bootstrap.bat` repeat `SELF_COMPILER` and `SELF_FLAGS`: change them
  together.
- A warning flag goes in `clang_warnings`, which every clang build takes (Linux's with
  `CC=clang`, and clang-cl but its first three, as clang-cl's `-Wall` is `-Weverything`), so a
  new one must pass on every app on all three (`build.sh release <app>` for each, as CI does).
- Compiles run at normal priority: a lower one keeps them on the Mac's efficiency cores.
- Test a change with `platforms/macos/build.sh`, `platforms/linux/build.sh` (gcc and clang) and
  `platforms\windows\build.bat` (clang-cl and cl) for an app in debug and release, and once
  with `CI=1`, which prints every command. A change to the rebuild: two builds at once after
  touching `build.c`.
- `verify.sh --remote` copies the tree without its `build/` folders but this one: a new copy
  step keeps `tools/build/` and leaves out its `bin/`, whose program is the Mac's. Its robocopy
  into the VM keeps the VM's own `bin/`.
