# tools/build

`build.c` is the desktops' build program (its top says what it does; the design and the steps
still to come are in `TODO_build.md`). The platforms' `build.sh` run `bootstrap.sh`, which
compiles it into `bin/` (gitignored) once; after that it rebuilds itself when `build.c` is newer.

- It includes nothing from `lib/` or `platforms/` and reads only the lists (`sources.txt`,
  `platforms/desktop/build_flags.txt`): a change that breaks the code it builds mustn't break
  the tool that rebuilds it. No Python and no third-party build tool.
- `bootstrap.sh` repeats `SELF_COMPILER` and `SELF_FLAGS`: change them together.
- A warning flag goes in `clang_warnings`, which every clang build takes; the Mac's apps pass it
  today, so a new one must pass on every app (`build.sh release <app>` for each, as CI does).
- Compiles run at normal priority: a lower one keeps them on the Mac's efficiency cores.
- Test a change with `platforms/macos/build.sh` for an app in debug and release, and once with
  `CI=1`, which prints every command.
