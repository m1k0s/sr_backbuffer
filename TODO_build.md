# One build program for the desktops (#348)

Every desktop app and the check driver are built by one small C program of ours,
`tools/build/build.c`, in place of `xcodebuild`, the Linux script's `xargs` job list,
`build.bat`'s compile loop and `check.mk`. The ESP32 stays on PlatformIO.

## Why

- Four ways to build the same sources: the Xcode project, `platforms/linux/build.sh`,
  `platforms/windows/build.bat` and `tools/check/check.mk` (with `regression.bat`'s own copy of
  its compiles). Each has its own flags, its own ccache set-up and its own way to run jobs.
- `build.bat` compiles one source at a time: cl without `/MP` before ccache, one source per
  call after it, so a cold Windows build uses one core.
- The Xcode project needs a target per app (12 now), synchronised folders and their exceptions
  for every new folder, and full Xcode on the Mac runner. ccache works on it only through
  `ccache_clang.sh` and five settings that turn Xcode's own caching off.
- The Mac's warnings are Xcode's `CLANG_WARN_*` and `GCC_WARN_*` settings, not `-Wall -Wextra`:
  a warning can fail on one desktop and not the other.
- `-j` is all cores everywhere it exists, with no way to leave some free.

## Constraints

- Nothing to install, learn or maintain from a third party: no CMake, Ninja, Meson, SCons,
  autotools, Bazel or the like. No Python for building: Windows doesn't have it.
- Only what each platform has with its compiler: Xcode's Command Line Tools on the Mac (clang,
  `codesign`, `dsymutil`, `iconutil`), a C compiler on Linux, Visual Studio's Build Tools on
  Windows (clang-cl, cl, `rc`). The one thing all three have is a C compiler.
- Parallel compiles, with a number of jobs that can be set, so a local build can leave cores for
  other work.
- The same command lines as now, so `run.sh`, `verify.sh`, `build.yml` and habits don't change.

## Usage

Unchanged for callers:

```sh
platforms/macos/build.sh [debug|release] [app] [flags]     # now no xcodebuild
platforms/linux/build.sh [debug|release] [app] [flags]
platforms\windows\build.bat [debug|release] [app] [flags]
```

New, on all three:

```sh
SR_JOBS=6 platforms/macos/build.sh release      # at most 6 compiles at once
platforms/linux/build.sh release -j 4           # the same, as an argument
```

Each script becomes a bootstrap of a few lines: it compiles `tools/build/build.c` into
`tools/build/bin/` (gitignored) if it isn't there, then runs it with the platform's name and
its own arguments. `build.bat` keeps `compiler.bat` to find Visual Studio first.

```sh
# platforms/macos/build.sh, in full
here=$(cd "$(dirname "$0")" && pwd)
"$here/../../tools/build/bootstrap.sh" || exit 1
exec "$here/../../tools/build/bin/build" macos "$@"
```

The program rebuilds itself when `build.c` is newer than it (nob.h's "go rebuild yourself"):
it compiles a new copy beside itself, renames itself aside (Windows allows renaming a running
executable, not overwriting it), moves the new one into place and runs it with the same
arguments.

## What it does

1. **Reads what the repository already says.** The app's folder (`apps/<app>/*.c`, `*.cpp`,
   and `*.m` on the Mac), its `sources.txt`, `platforms/desktop/build_flags.txt`, the
   platform's own sources, and for the check driver `tools/check/configurations.txt` and
   `examples.txt`. Nothing new to keep in step: a new app is a folder, on every desktop.
2. **Turns them into commands.** A table per compiler family holds the flags that differ:
   gcc and clang (`-std=gnu99 -c -o`), clang-cl and cl (`/std:c11 /c /Fo`), the warning sets,
   optimisation per configuration, the default pixel format unless the flags name one, and
   ccache in front of the compiler when it is on `PATH` and `SR_CCACHE` isn't `0`.
3. **Runs them, N at a time** (below), and stops starting new ones after the first failure.
4. **Links**, then does the platform's packaging: the Mac's bundle (below), Windows' `rc`, and
   every desktop's copy of `resources/` beside or inside the app.

It compiles every source on every build and lets ccache skip the unchanged ones, as the scripts
do now. Dependency tracking (`-MMD`, cl's `/showIncludes`) is only worth adding if a build
without ccache proves too slow.

## Jobs

- **Processes, not threads.** A compile is a process, so the pool is a list of up to N running
  children: start one per free slot, wait for any to finish, start the next. POSIX:
  `posix_spawnp` and `waitpid(-1)`. Windows: `CreateProcess` and `WaitForMultipleObjects`, which
  waits on at most 64 handles, so N is at most 64.
- **N:** `-j N`, else `SR_JOBS`, else the number of cores less two (at least one), or every
  core on a CI runner (`CI` set). On Apple silicon "cores" means the performance cores
  (`sysctl hw.perflevel0.logicalcpu`): a compile on an efficiency core finishes last and holds
  up the link.
- **No lower priority.** Compiles run at normal priority. macOS's background priority put CI
  jobs on the efficiency cores and made them seven times slower (`65fb4c96`). Leaving cores
  free is what `-j` is for.
- **Output in one piece.** Each child writes its output to a temporary file of its own, which
  the program prints whole when the child exits, so errors from parallel compiles don't mix.
  Files rather than pipes: a pipe that nobody reads blocks its writer once full.
- **Printing commands.** On a CI runner each command is printed before it runs, as now; locally
  the program prints only errors and its last line.

### Why not the app's job system

`platform_run_parallel` (`platforms/posix/platform_posix.c`, `platforms/windows/src/platform_windows.c`)
is the wrong tool here:

- It runs functions on threads. Compiles are processes: the build program only starts them and
  waits. Threads would each start a process and block on it, which is the loop above with a
  thread pool and semaphores added.
- Its pool has one thread per core, fixed when it starts. It has no way to run fewer, and adding
  one would change `platform.h`, the app API, for the build tool's sake.
- It would make the build tool depend on the code it builds: `platform.h` includes
  `sr_backbuffer.h` for `sr_job_t`, and the platform files bring the desktop layer and its link
  libraries into the bootstrap. A change that breaks `platform_posix.c` would then break the
  tool needed to rebuild it.

The build tool is self-contained: one C99 file with the platform's own headers and nothing from
`lib/` or `platforms/`.

## The Mac without Xcode

What `xcodebuild` does now, and what replaces it:

| Xcode | `build.c` |
|---|---|
| Compiles `.c`, `.cpp`, `main_macos.m` | clang, with `-fobjc-arc` for the `.m`, the deployment target `-mmacosx-version-min=14.4` |
| Links | clang, with `-framework Cocoa -framework IOKit -framework IOSurface -framework QuartzCore` and `-dead_strip` |
| The `CLANG_WARN_*` and `GCC_WARN_*` settings | Explicit flags: `-Wall -Wextra -Werror`, as on Linux, with `-Wdocumentation -Wstrict-prototypes -Wshorten-64-to-32 -Wenum-conversion -Wuninitialized -Wcomma -Wunreachable-code` and the rest translated one by one. Shared by every clang (Linux's and clang-cl too), so the warnings that now fail only on the Mac fail on all three |
| `Info.plist`, generated | Written from a template in `build.c`: `CFBundleExecutable`, `CFBundleName`, `CFBundleIdentifier` (`com.steliaros.` and the app's name, `_` as `-`, the test app's `backbuffer`), `CFBundlePackageType APPL`, `CFBundleIconFile AppIcon`, `LSMinimumSystemVersion 14.4`, `NSPrincipalClass NSApplication` |
| The asset catalogue (`actool`, full Xcode only) | A committed `platforms/macos/AppIcon.icns`, written by `tools/icons/make_icons.py` from the same PNGs. An `.icns` file is a header and the PNGs, so the standard library writes it |
| `Contents/Resources/resources` from the app's `resources/` | A copy of the folder, as on the other desktops |
| Release `.dSYM` | `dsymutil` |
| Signing: "Apple Development", team `7WP4V692U3`, hardened runtime | `codesign --force --options runtime --entitlements <generated> -s <identity>`. The identity is `SR_SIGN`: "Apple Development" by default, `-` for an ad-hoc signature, `none` to skip; `build.yml`'s GitHub job sets `-` in place of `CODE_SIGNING_ALLOWED=NO`. The generated entitlements hold `com.apple.security.get-task-allow`, which Xcode adds to a development signature so a debugger can attach |

Two findings from the current build:

- `platforms/macos/backbuffer.entitlements` (the app sandbox, user-selected files) is in the
  project but no target uses it: the built apps carry only `get-task-allow`. The new build signs
  as the current one does, and the file is deleted. Turning the sandbox on would be an issue
  of its own: it changes where the apps' files go.
- Without explicit modules or Xcode's build session file, ccache caches every Mac compile
  directly, with no depend mode or modules sloppiness: `ccache_clang.sh` is deleted.

No Xcode project stays for debugging: an editor's debugger (Zed's, nvim's), standalone `lldb`
and Instruments, which starts or attaches to the built app, cover it.

## iOS and Android

Neither platform exists yet (#177, #178). The program is meant to build both, so neither brings
back a project file or a third-party build system.

**iOS** builds like the Mac, as another clang target, with four differences:

- **It needs Xcode installed**, though not `xcodebuild` or a project: the iOS SDK and the
  simulator come only with Xcode, not the Command Line Tools. The program finds the SDK through
  `xcrun --sdk iphoneos` (`iphonesimulator`) and compiles with `-target arm64-apple-ios<min>`
  (`-simulator`).
- **A flat bundle** (`<app>.app/<app>`, no `Contents/`) and an `Info.plist` with the iOS keys
  (`MinimumOSVersion`, `UIDeviceFamily`, `UILaunchScreen`, `CFBundleSupportedPlatforms`). The
  icon goes through `xcrun actool`, which comes with that Xcode.
- **Signing on a device needs a provisioning profile**, embedded as `embedded.mobileprovision`,
  with entitlements naming the team and app identifier. Xcode's automatic signing makes and
  renews one; without it, the program uses a wildcard (`com.steliaros.*`) development profile
  from `~/Library/Developer/Xcode/UserData/Provisioning Profiles`, which Xcode or the developer
  site makes once. The apps need no capabilities, so a wildcard profile is enough. The simulator
  takes an ad-hoc signature.
- **Running** is `xcrun simctl install` and `launch` on the simulator, and `xcrun devicectl
  device install app` and `device process launch` on a device, from `run.sh`.

**Android** builds with the NDK's own clang, as another cross target in the same program.
Unlike the ESP32, there is nothing to hand off. PlatformIO carries ESP-IDF's components, linker
scripts, bootloader and partition tables, which aren't worth redoing. The NDK is a clang and a
sysroot, so its compiles are the Linux ones with another `--target` (`aarch64-linux-android<api>`).
`ndk-build` would be one more language (`Android.mk`) on top of make, and Gradle is ruled out.

- **`NativeActivity`, not `GameActivity`.** `NativeActivity` is in the platform and needs no
  Java: `android_native_app_glue.c` comes with the NDK and compiles with the app.
  `GameActivity` is an AAR of Java and C, whose Java needs compiling and `d8`, the road back to
  Gradle.
- **Packaging** uses the SDK's build-tools: `aapt2 link` for the manifest into an APK, the
  `.so` added under `lib/arm64-v8a/`, then `zipalign` and `apksigner` with a debug key.
  `apksigner` and `keytool` need a Java runtime: Android Studio's bundled one, found through
  `JAVA_HOME` or the SDK's location.
- **Running** is `adb install` and `adb shell am start`, from `run.sh`.
- **Needs:** the NDK and the SDK's build-tools and platform-tools, all from Android's SDK
  manager. Nothing else.

## The check driver

`regression.sh`, `coverage.sh` and `regression.bat` keep running the drivers and comparing hashes.
Their builds go through the same program:

```sh
tools/build/bin/build check [configuration ...] [--sanitize] [--coverage] [-j N]
```

It builds every configuration's driver and the examples, in parallel across all of them as
`check.mk` does, and on Windows as well. `check.mk` and `regression.bat`'s `:compile` and
`:build_and_run` are deleted, and the parallel runs of configurations in `regression.bat` shrink to
running the drivers. `--compare` builds an older revision's driver with that revision's own build
tool, as it builds with that revision's own `check.mk` now. A revision from before the tool
has no `tools/build/`: `regression.sh` falls back to its `check.mk` (on Windows, `--compare`
doesn't exist).

## Steps

Each one is a sub-issue of #348 and lands on its own, with every platform passing and its own
notes (the platform's `AGENTS.md`, its runner's in `tools/ci/`) updated in the same change.

1. **The program, on the Mac** (#349). `build.c` with the POSIX pool, `bootstrap.sh`, and the Mac's app
   builds, bundle and signing. Checked against an `xcodebuild` build of each app: the same
   `Info.plist` keys but Xcode's `DT*` and `BuildMachineOSBuild`, the icon in the Dock, the same
   signature flags and entitlements (`codesign -dvv`), `--snap` frames the same, and the app
   runs. `build.yml`'s macOS jobs need only the Command Line Tools. The Xcode project stays until
   the step passes CI, then goes, with `ccache_clang.sh` and the entitlements file. The root
   `AGENTS.md` loses the Xcode target for a new app and the Xcode entry for a new folder;
   `tools/ci/5_mac_runner.md` installs the Command Line Tools in place of Xcode.
2. **Linux** (#350, after #349). `build.sh` becomes the bootstrap; the `xargs` job list goes.
3. **Windows** (#351, after #349). The Win32 pool, `bootstrap.bat`, and `build.bat` as a
   bootstrap after `compiler.bat`. The first parallel Windows build.
4. **The check driver** (#352, after the other three), as above.

## Size

About 600 to 900 lines of C99: the pools (about 100 lines each for POSIX and Win32), reading
the lists, the flag tables, the Mac bundle and signing, the self-rebuild, and the check builds.
It replaces about 2,200 lines: the Xcode project (1,650), `check.mk` and the compile logic in
the three build scripts and `regression.bat`.

## Decided

- **No Xcode project for debugging.** Editors' debuggers, `lldb` and Instruments cover it.
- **Default jobs:** the cores less two locally, every core on CI. Tune it later if needed.

## Open questions

- **One entry point.** A root `build` and `run` (`.bat` on Windows) could pass through to the
  platform's own: the host's by default, or a platform named first (`build ios`,
  `build android`), which suits the cross targets best, as they have no host of their own. The
  per-platform scripts stay, as everything already calls them. To decide by step 1's end.
