# tools/build

`build.c` is the desktops' build program (its top says what it does; the design and the steps
still to come are in `TODO_build.md`). The platforms' `build.sh` run `bootstrap.sh`, which
compiles it into `bin/` (gitignored) once; after that it rebuilds itself when `build.c` is newer.

- It includes nothing from `lib/` or `platforms/` and reads only the lists (`sources.txt`,
  `platforms/desktop/build_flags.txt`): a change that breaks the code it builds mustn't break
  the tool that rebuilds it. No Python and no third-party build tool.
- `bootstrap.sh` repeats `SELF_COMPILER` and `SELF_FLAGS`: change them together.
- A warning flag goes in `clang_warnings`, which every clang build takes (Linux's with
  `CC=clang`), so a new one must pass on every app on both (`build.sh release <app>` for each,
  as CI does).
- Compiles run at normal priority: a lower one keeps them on the Mac's efficiency cores.
- Test a change with `platforms/macos/build.sh` and `platforms/linux/build.sh` (gcc and clang)
  for an app in debug and release, and once with `CI=1`, which prints every command.
- `verify.sh --remote` copies the tree without its `build/` folders but this one: a new copy
  step keeps `tools/build/` and leaves out its `bin/`, whose program is the Mac's.
