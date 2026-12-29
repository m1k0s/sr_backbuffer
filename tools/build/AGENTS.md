# tools/build

`build.c` is the desktops' build program, for the apps and the check driver (its top says what
it does). The platforms' `build.sh` and `tools/check`'s scripts run `bootstrap.sh` (`build.bat`
and `regression.bat` `bootstrap.bat`, with cl), which compiles it into `bin/` (gitignored) once,
as `build-<uname -s>-<uname -m>` (`build.exe`) so hosts sharing a tree keep their own, and
prints its path; after that it rebuilds itself when `build.c` is newer. Its POSIX and Win32 parts
are side by side under `#if defined(_WIN32)`; each platform compiles only its own builder.

- It includes nothing from `lib/` or `platforms/` and reads only the lists (`sources.txt`,
  `platforms/desktop/build_flags.txt`): a change that breaks the code it builds mustn't break
  the tool that rebuilds it. No Python and no third-party build tool.
- `bootstrap.sh` and `bootstrap.bat` repeat `SELF_COMPILER` and `SELF_FLAGS`: change them
  together.
- A warning flag goes in `clang_warnings`, which every clang build takes (Linux's with
  `CC=clang`, and clang-cl but its first three, as clang-cl's `-Wall` is `-Weverything`), so a
  new one must pass on every app on all three (`build.sh release <app>` for each, as CI does)
  and on the check driver (`regression.sh`, `regression.bat`).
- Compiles run at normal priority: a lower one keeps them on the Mac's efficiency cores.
- `regression.sh --compare` builds an older revision's driver with that revision's own program
  (`build check --out`), or its `check.mk` before there was one: keep `check`'s options
  working for later revisions' scripts.
- `objects` compiles a tool's sources as `check` does (`tools/assets/make_pack.py`): test it with
  `check_make_pack.py`, with gcc and clang.
- `join` makes one source of several for the Unity package: test it with `unity_exporter/native/build.sh`,
  which compiles what it wrote.
- Test a change to `check` with `tools/check/regression.sh`, `--sanitize`, `--compare`,
  `coverage.sh` and `regression.bat` with clang-cl and cl.
- CI builds `--trace` but not `--tracy DIR`, as it has no checkout of Tracy: after a change to it,
  to the probes' hooks, to `desktop_profiler_*` or to `desktop_tracy.c`, build with it on all three
  desktops.
- Test a change with `platforms/macos/build.sh`, `platforms/linux/build.sh` (gcc and clang) and
  `platforms\windows\build.bat` (clang-cl and cl) for an app in debug and release, and once
  with `CI=1`, which prints every command. A change to the rebuild: two builds at once after
  touching `build.c`.
- `verify.sh --remote` copies the tree without its `build/` folders but this one: a new copy
  step keeps `tools/build/` and leaves out its `bin/`, so `--delete` keeps the host's program.
  Its robocopy into the VM keeps the VM's own `bin/`.
