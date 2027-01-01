# Regression tests and coverage

`check.c` draws every scene the demo app can show, each in frames of its own: at angles all
the way round and pans near and far, in small scissors, on banded displays (drawn and sent a
band of rows at a time) and on displays resized between frames, then the Nuklear demo with
the mouse moved and clicked. It hashes what each frame sends to the display. It also checks
what draws nothing (allocations failing in each function that makes something, the attribute
steppers, the display's wait, and in `check_scene.c` `sr_3d_scene.h`'s storage, tree, world
transforms, camera, light, drawing order, picking and animation, and in `check_assets.c` the prefabs and
scenes of `sr_assets.h`, damaged ones too), and fails the run if one goes wrong. The scripts here
build it and use those hashes:

| Script | What it does |
|---|---|
| `regression.sh` | Checks that every scene, and every example (`examples.c`), draws exactly what it did (macOS, Linux). |
| `regression.bat` | The same check on Windows, with clang-cl or cl. |
| `coverage.sh` | Measures how much of `sr_backbuffer.h` and `sr_3d.h` the frames, and the perf suite, run. |
| `codegen.py` | Checks the ESP32 build's pixel loops against `codegen.txt` (any platform, after `pio run`). |
| `check_trace.py` | Checks a file that an app's `--trace` wrote (`docs/profiling.md`): that the probes nest on every thread and the counters add up. |
| `standalone.sh` | Checks that the headers, copied out of the repository, build as C99 and as C++20 with clang and GCC and draw the same pixels, and that a header refuses another release's `sr_backbuffer.h` (macOS, Linux). |
| `esp_idf.sh` | Checks that the ESP-IDF component builds in a project (`esp_idf/`) in both of its pixel formats, for an ESP32-S3 and an ESP32-C3, and that the project, run in ESP-IDF's emulator, draws the same pixels as a computer. There, the project reads the resource pack that was flashed with it. Builds the component's examples (`examples/`) (macOS, Linux; with Docker or ESP-IDF). |
| `package.py` | Checks that the PlatformIO package (`library.json`) builds in a project for a computer, in each pixel format, and draws the same pixels as the headers alone. With `--esp32`, builds a new Arduino project, a new ESP-IDF one and the examples, and checks the resource pack that an upload writes (macOS, Linux; with PlatformIO). |
| `arduino.sh` | Checks that no code uses Arduino's APIs, so the ESP32 platform builds on plain ESP-IDF (macOS, Linux). |

Each builds the driver in several configurations (`configurations.txt`): the pixel formats,
the ESP32's settings, `sr_3d.h` without perspective correction, the triangle rasterisers, and
the probes with hooks that check that they nest on every thread (`check_probes.c`). The
golden hashes in `golden/` are the same on clang, gcc, clang-cl and cl, so a test that passes on
one passes on every one. `tools/verify.sh` (`tools\verify.bat` on Windows) runs them on this
machine, and GitHub on Linux on every push. With the local CI (the maintainer's setup in the
root `AGENTS.md`), `tools/ci.py` runs them on Linux and with both Windows compilers.

## When the regression test fails

Run it after any change that could alter what is drawn:

```bash
tools/check/regression.sh
```

`tools/build`'s program builds it (`build check`, at the top of `tools/build/build.c`), every
configuration's files at once, and ccache skips the sources that haven't changed where it is on
`PATH`. Every configuration and example takes about 20 seconds on a recent Mac, most of it
running them. While iterating, one or two configurations are enough
(`regression.sh macos esp32`); run them all before a commit. Each configuration says
`unchanged`, or `changed` and the setting and scene whose pixels changed (`frame shapes`,
`banded32 text`, ...), and the last line says what to run next:

```
macos: changed (setting, scene):
  frame shapes
  frame rect_multi_color
  ...
to see what changed: tools/check/regression.sh --compare macos esp32
```

### See what changed

```bash
tools/check/regression.sh --compare macos
```

One configuration is usually enough. This builds the library and scenes as they were at the
last commit that changed `golden/` (the commit whose pixels the golden hashes are) beside the
working tree's, finds every frame that differs, and prints:

```
building 3502624 "Regression tests: ..." (the last commit to change golden/): its library and scenes
macos: 2801 frames differ from 3502624
  macos scissors 3d: 1, 7, 3 pixels changed in frames 0, 2, 6, within 34x31 at (257,72); most in tools/check/build/regression/compare/macos/scissors-3d-2-zoom.png
  ...
see tools/check/build/regression/compare/index.html
3502624's source (to diff against the working tree): tools/check/build/regression/compare/rev-3502624
```

Open the page:

```bash
open tools/check/build/regression/compare/index.html
```

It shows up to three frames of each changed scene, each as three panels: before, after, and
the pixels that changed in red over a dimmed copy of the frame, and up to three of each scene
only the working tree draws, alone: `--compare` is also how to see a new scene. Above each
changed frame is its zoom, the box around its changed pixels enlarged in the same three panels.
A line per scene says how many pixels changed and where: when few did, look at the zoom it
names rather than the whole frame.

To find the code that did it, diff that revision's source against the working tree (it holds
`lib/` and `apps/`), with any diff tool:

```bash
bcomp tools/check/build/regression/compare/rev-3502624 .
```

`--compare REV` compares against another revision instead, such as `HEAD` to see only what
the working tree's uncommitted changes did. When the driver uses API REV's library lacks, REV
is drawn by its own driver: frames are matched by id, and those only one side draws are listed
by scene.

### Then, one of two things

- **It's a bug.** Fix it (or undo it) until `regression.sh` says `unchanged` everywhere.
- **The change is meant to alter the pixels.** Check on the compare page that it changes
  what was intended and nothing else, then rewrite the golden files and commit them with the
  change, so that its diff shows which scenes it changed:

  ```bash
  tools/check/regression.sh --update
  ```

`--update` is the only way the golden files change: on Windows, `regression.bat` only checks.

### Failing on Windows alone

The compilers agree on every hash, so a change in what is drawn fails on Linux and macOS too,
where `--compare` shows it. A failure on Windows alone means cl or clang-cl computes something
differently (a conversion, a shift, an intrinsic): build the app there with the same
configuration's defines and compare by eye.

`the check driver failed` with `exit code 0, 0 bytes of hashes` means that something killed the
program. Defender takes a newly built one for malware now and then (`Trojan:Win32/Sabsik.FL.A!ml`,
a guess from how it looks), kills it, which leaves an exit code of 0, and moves its file into
quarantine. `Get-MpThreatDetection`, in an elevated PowerShell, names the files it took. The test
has checked nothing then: run it again.

### Memory errors and undefined behaviour

```bash
tools/check/regression.sh --sanitize [configuration ...]
```

runs the same check built with AddressSanitizer and UndefinedBehaviorSanitizer (macOS and
Linux, into `build/sanitize`), and fails at the first error with its stack: a stale pointer or
an overrun that happens to draw the right pixels still fails. Run it after changing how the
library allocates or frees, or what a failed allocation leaves behind; the CI's Linux job runs
it. Undefined behaviour already filed as an issue is suppressed in `ubsan.supp` until it is
fixed.

## Adding a scene

A new scene goes into `scene_list` in `check.c` as well as into the app, then:

```bash
tools/check/regression.sh --update
```

adds its hashes. `coverage.sh` then shows what of the library it reaches that nothing did
before.

To look at a scene, or any frame, without editing the app:

```bash
tools/check/regression.sh --show shapes                   # each angle, unpanned, as PNGs
tools/check/regression.sh --show esp32 banded7/shapes/6   # one frame, in one configuration
```

It writes them to `build/regression/show` and lists each with its angle and pan.

## The examples

`examples.c` is a platform without a window for the examples in `apps/` that `examples.txt`
names. Each is built with it into an executable of its own, in the `esp32` configuration's
defines, its resources copied beside it as a desktop build copies them, and run with its clock
starting at 0 and moving on a 60th of a second a frame. For 6 seconds the same keys are pressed
in every run (space each second, then the arrows), so that the games start and play; or if there
is a `scripts/<example>.txt`, its commands are run to its end instead. Its frames are hashed, a line per example and
second in `golden/examples.txt`. `regression.sh` and `regression.bat` check them by default,
and take `examples` as a name beside the configurations:

```bash
tools/check/regression.sh examples
tools/check/regression.sh --compare examples
```

`--compare` shows the first changed frame of each changed second, 3 an example at most. A new
example that should be checked goes into `examples.txt`, then `--update examples` adds its
hashes. Left out are the apps whose frames depend on the machine (`hello_platform`) or on a
board (`power_test`).

A script has the commands of the desktops' `--script` (`docs/scripting.md`), so
`platforms/macos/run.sh release <example> -DREPORT_SNAPSHOT=1` can try one out. Leave `snap` out
of it: it logs a line, which fails the check, and `--dump` writes the frames. Name what it
clicks where the app has names (`docs/scripting.md`): one that isn't in view fails the check, and so
does a widget without a name in any frame of the script. Positions are pixels at the size the app asks
for (536x240 if none), so a click by position can miss without an error once the app's layout changes:
when a scripted example's hashes change, look with `--compare` that each such input still does what the
comment above it says, and move those that don't. `--compare` gives
both revisions the working tree's script.

## Coverage

```bash
tools/check/coverage.sh
```

Builds the driver with clang's source-based coverage in every configuration, runs them, and
prints each one's report, then, merged across them, the functions no configuration runs and
the stretches of lines inside the rest none reaches. Each configuration's HTML report is in
`build/coverage/<configuration>/html/index.html`. It takes a few minutes; on Linux it needs
`clang` and `llvm` installed.

## The ESP32's pixel loops

```bash
~/.platformio/penv/bin/pio run -e T-Display-S3-AMOLED-touch
tools/check/codegen.py
```

GCC's register allocation and its choice of the Xtensa's zero-overhead loops swing with small
changes anywhere in a function, and a loop that loses either is slower on the device.
`codegen.py` reads every innermost loop of each function with pixel loops (`CHECKED` in it: the
scanlines of `sr_3d.h` and `sr_backbuffer.h`, and `sr_backbuffer.h`'s fills, lines, blits and
edge walks) in the timed env's build, Duff's devices included, and compares it with
`codegen.txt`: whether it is a zero-overhead loop, its instructions, its stack accesses (values
that didn't fit in registers) and its calls. It fails when one gets worse,
naming the function and the loop, and says when one got better. It also prints each function
whose size changed by 5% or more, which can move a loop and slow it with the loop unchanged, and
refuses a build older than the sources. A new variant of a checked function (its name and a
suffix) fails as new until recorded. Either way, look at the change with `--against master`
(below): a loop with fewer instructions can be slower for the constants it loads again, which
`codegen.txt` doesn't count. Then time it on the device (`platforms/esp32/AGENTS.md`) and record
the loops:

```bash
tools/check/codegen.py --update
```

and commit `codegen.txt` with the change. `tools/verify.sh` runs it after building every env,
as does the local CI. `--build` runs the `pio run` first: `tools/precommit.sh` runs it after a change to `lib/`.
`--disasm FUNCTION` prints any function of the build, decoded as the check decodes it, with its
innermost loops; `--build --flags "-DTEST_PERF=1"` builds those flags first, since
`tools/board.py` puts the normal build back in `.pio` after flashing another.

`--against OLD [NEW]` compares two versions of the code without a board, each a git revision or a
variant of `sr_3d.h` or `sr_backbuffer.h` in a folder of its own (NEW is the working tree by
default):

```bash
tools/check/codegen.py --against master
tools/check/codegen.py --against master /tmp/variant/sr_3d.h
```

It prints the functions whose instructions differ, leaving out what only a move changes, and
their loops whose counts differ, with one count more than `codegen.txt` has: the constants a loop
loads again each time round (`l32r`). It takes 45 seconds, or 10 for versions already compiled. An
entry that got slower and runs none of those functions was slowed by where its code landed.

`--sizes REV` builds a git revision and the working tree apart from `.pio`, prints each function
of the firmware whose size differs, and gives the `tools/board.py` arguments that pad them to the
same size, to tell a slowdown from code that moved. The constants between functions change size
too: `--match-addresses` with it builds the perf suite of both, padded, until the functions in
flash start at the same addresses, and gives the arguments for that.
