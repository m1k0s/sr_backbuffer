# AGENTS.md

For AI coding agents: what applies everywhere. Each area's traps are in its folder's `AGENTS.md`.
How the code works is in its comments and Doxygen. **Maintainer's setup**, at the end, applies
only with access to the local CI; there it overrides the rest.

## What this is

**`sr_backbuffer`**: a single-header, fixed-point software rasteriser (2D primitives, text,
bitmaps and pixmaps, triangle interpolation, a small 3D mesh pipeline), a **Nuklear** UI
backend that renders through it, and a test app that runs on four platforms, all building the
same shared code behind a thin platform layer:

- **ESP32-S3** (primary): PlatformIO and Arduino, for small SPI, QSPI and parallel
  panels. Hence `PROGMEM`, 565 pixels and fixed point.
- **macOS** (AppKit), **Linux** (Xlib) and **Windows** (Win32 and GDI): harnesses for
  developing the library.

## Layout

- `lib/backbuffer/sr_backbuffer.h`: the library (displays, banding, recording). `backbuffer.dox`
  is its Doxygen config, which generates `docs/backbuffer/` (gitignored). Notes:
  `lib/backbuffer/AGENTS.md`.
- `lib/nuklear/`: the Nuklear renderer. Notes: `lib/nuklear/AGENTS.md`.
- `lib/sr_3d/`: `sr_3d.h`, the 3D pipeline; it depends on `sr_backbuffer.h` alone. Notes:
  `lib/sr_3d/AGENTS.md`.
- `lib/sr_3d_scene/`: `sr_3d_scene.h`, the scene graph. Notes there.
- `lib/sr_assets/`: asset packs (`sr_assets.h`). Notes there.
- `apps/content/`: generated fonts (`tools/fonts/make_fonts.py`) and meshes shared by apps; an
  app's own meshes are in its `meshes/`. Single headers, included by bare name.
- `apps/shared/`: the library's and fonts' implementation files, which the ESP-IDF component and
  (through `sources.txt`) every app but `hello_*` build: one path, for ccache.
- `CMakeLists.txt`, `project_include.cmake`, `Kconfig`, `idf_component.yml`: the ESP-IDF
  component; `library.json`: the PlatformIO package; `examples/`: projects using them.
- `apps/demo/`: the test app every platform builds: `app.c`, the scenes (`tests*.c`), the perf
  suite (`tests_perf.c`). Notes: `apps/demo/AGENTS.md`.
- `apps/hello_2d_world/`, `hello_3d_world/`, `hello_platform/`, `orbit_camera/`,
  `animation_viewer/`, `animated_crate/`, `particle_fountain/`, `procedural_worlds/`: one-file examples; `scene_raid/`
  one file and its pack; `pack_viewer/` the desktops' viewer of the packs in its `resources/`.
  `alien_march/`, `alien_march_3d/` (one game, `game.h`, in 2D and 3D) and `ruin_dash/`: games.
  `power_test/`: a board's current on a USB meter.
- `platforms/common/`: `app.h` and `platform.h`, the app/platform interface. Notes:
  `platforms/common/AGENTS.md`.
- `platforms/<name>/`: each platform's entry point, `config.h`, build files and notes
  (`platforms/<name>/AGENTS.md`). `platforms/posix/` has what macOS, Linux and the
  check driver share; `platforms/desktop/` what the three desktops share (`platform_desktop.h`;
  `thread_pool.h`, also the C# bindings'): a new desktop starts from it; logic two share goes in it.
- `platformio.ini`: every ESP32 env (`platforms/esp32/AGENTS.md`).
- `docs/`: guides (`esp32.md`, `profiling.md`, `live_profiling.md`, `scripting.md`), also wiki pages; their
  images and the README's; `issue_numbers.json` and `commit_map.txt`
  (commit hashes from before the history rewrite to today's).
- `tools/check/`: `check.c` hashes every scene's frames and the Nuklear demo's, `examples.c` the
  examples'; `regression.sh` (`.bat`) compares them with `golden/` in each of
  `configurations.txt`; `coverage.sh` measures what they and the perf suite run; `standalone.sh`
  builds the headers alone, in C and C++, `esp_idf.sh` the component, `package.py` the package;
  `codegen.py` checks the ESP32 build's pixel loops against `codegen.txt`, `check_trace.py` a
  `--trace`.
- `tools/docs/`: `doxygen2md.py`, the API wiki's pages from the headers' Doxygen;
  `tools/land_wiki.py` publishes them. `perfetto_picture.py`: a trace's frame as a picture. Notes:
  `tools/docs/AGENTS.md`.
- `tools/build/`: `build.c`, the program every desktop's `build.sh` (`build.bat`) runs. Notes:
  `tools/build/AGENTS.md`.
- `tools/board.py`: builds, flashes and reads a board (`pad_function.py`: its assembler shim,
  `pio_lock.py`: its lock on `.pio`, `qemu.py`: its emulator).
- `tools/loc.py`: lines of code, and Claude's share.
- `tools/retro.py`: digests of agent sessions, which hooks in `.claude/` log, for `/retro`.
- `.claude/skills/`: procedures loaded when used: `/start`, `/sync`, `/land`, `/perf`, `/retro`.
- `tools/precommit.sh`: the pre-commit check; `tools/verify.sh` (`.bat`): CI's, locally.
- `tools/ci/`, `tools/ci.py`, `tools/ci_inputs.py`, `tools/land.py`, `tools/issues.py`: the
  maintainer's (see the end).
- `tools/icons/make_icons.py`: Linux and Windows icons from the Mac's; rerun when it changes.
- `unity_exporter/`: the Unity package: exports meshes and packs, live view, C# bindings (`native/`).
  Notes in both.
- `external/Nuklear-4.13.4`: vendored, with deliberate local edits (`nuklear.h`,
  `demo/common/canvas.c`, `overview.c`, `style_configurator.c`, `calculator.c`); `demo/demo.c`
  is ours. Avoid new edits: fix it in our code if that can be done. One that must be made is small
  and sits between `/* ==== sr_backbuffer: local edit begins (not in upstream Nuklear) ==== */` and
  `/* ==== sr_backbuffer: local edit ends ==== */`, with why. Older edits aren't marked: when
  upgrading, diff against the upstream tag and carry them all over.

## Build and run

Every desktop builds and runs alike (release by default; `app` is a folder in `apps/`,
the test app by default, either before the other; `-j N` or `SR_JOBS` the compiles at once;
`-h` the usage and the apps; flags such as `-DTEST_NUKLEAR=1` go to the compiler, and a pixel
format among them replaces the default), into `platforms/<name>/build/<configuration>/`:

```bash
platforms/macos/build.sh [debug|release] [app] [flags]     # tools/build/build.c
platforms/macos/run.sh [debug|release] [app] [flags]       # build (always) + open the app
platforms/linux/build.sh [debug|release] [app] [flags]     # on Linux; run.sh builds and runs
platforms\windows\build.bat [debug|release] [app] [flags]  # on Windows (CC=cl for cl); run.bat
~/.platformio/penv/bin/pio run              # every ESP32 env (SR_APP=<app> for another app)
~/.platformio/penv/bin/pio run -e T-Display-S3-AMOLED-touch   # one env (-t upload to flash)
```

- **Two gates.** *Commit* on your task's branch without asking, once `tools/precommit.sh`
  passes (a minute). *Land* on master with every platform passing (`tools/verify.sh`; with the
  local CI, `tools/ci.py`) and the user's OK. A new build or configuration goes in
  `.github/workflows/build.yml` and the verify scripts.
- **Warnings are errors** everywhere, and some only show in one configuration (plain `inline` in
  C gives no linkable symbol at -O0: use `static inline`). Every clang build (the Mac, Linux's
  `CC=clang`, clang-cl) adds `-Wdocumentation`, `-Wshadow` (not for the `hello_*` apps), strict
  prototypes, 64-to-32 and enum conversion and uninitialised variables (`build.c`'s
  `clang_warnings`); GCC wants full braces in nested initialisers; `cl` rejects a `const` local
  as a static initialiser, which clang and gcc accept; MSVC has no `__builtin_*` or
  `__attribute__`, so use the library's shims (`SR_ALWAYS_INLINE`, `SR_NOINLINE`, `SR_NOIPA`,
  `SR_CLZ32`, `SR_CLZ64`, `SR_CTZ32`, `SR_POPCOUNT32`, `SR_BSWAP16`, `SR_NEVER_TAKEN`) and add
  one beside them for anything new.
- **Regression tests:** `tools/check/regression.sh` after any change that could alter
  pixels, with `--sanitize` too before `tools/ci.py` when a change keeps a pointer past a
  call. A change meant to alter them looks with `--compare`, then runs `--update` and commits
  the golden files' diff with it (`tools/check/README.md`). The hashes are the same on clang,
  gcc, clang-cl and cl only without fused multiply-adds (`-ffp-contract=off`): Nuklear lays out
  in floats. Run the app too when a change affects rendering, and see it with
  `--snap FILE.png`, motion with `--record FILE`, or what clicks, drags and keys do with
  `--script FILE` (`docs/scripting.md`), never a screen capture or a temporary hook in the app. The Mac's Pythons have no PIL: Read shows a PNG, `sips` crops and scales it
  (`-c H W --cropOffset 1 1` for the top left: `0 0` crops the centre). The Mac has no `timeout`.
- The Mac's Pythons (Apple's `python3` and MacPorts') have PyYAML: read YAML such as
  `build.yml` with `python3` and `import yaml`, not Ruby. The repo's tools use the standard
  library alone.
- A background command runs unpiped (no `| tail`): its output file shows progress while it
  runs, and a prompt such as Touch ID's; read its end once it finishes.
- Performance is measured on the ESP32, not the hosts: `/perf` (`.claude/skills/perf/`).
- Builds take whole folders: a new file in an existing folder needs no edit. A new folder goes
  into `platforms/desktop/build_flags.txt`, `platformio.ini`, `compile_flags.txt` and, in `lib/`,
  `CMakeLists.txt`, `idf_component.yml` and `library.json`. A new app
  is a folder in `apps/` (`sources.txt` names what it builds from elsewhere; `resources/` holds
  files it ships).
- `compile_flags.txt` and `.clangd` (root only: a second confuses editors) set up clangd for
  shared and Mac code. `.clangd` defines a single header's `*_IMPLEMENTATION` only while that
  header is edited: for every file, it breaks the files that include it.

## Platform differences

Deliberate, and set per platform, never in shared code:

| Setting | macOS, Linux, Windows | ESP32 |
|---|---|---|
| Pixel format | `SR_PIXEL_RGB565` (`build.sh`, `build.bat`, unless the flags pick one) | per env |
| Nuklear examples in `demo()` | all (`INCLUDE_ALL`) | `INCLUDE_CALCULATOR`, `INCLUDE_CALCULATOR_COMPACT` |
| Display size, border | `DISPLAY_*` in `app.c` or the build flags | the panel's; border widened to `safe_inset` (16) |
| Buttons, touch | arrow keys and space; no touch | per board in `platforms/esp32/lib/sr_esp32_board/board_*.c` |

Shared code never includes platform headers (`<Cocoa/Cocoa.h>`, `<X11/Xlib.h>`, `<windows.h>`,
`<Arduino.h>`): platform code goes behind `platform.h`.

## Conventions

- C99 for the library, the apps, the tests and the platforms; `main_esp32.cpp` is C++,
  `main_macos.m` Objective-C. No C11 atomics: the compilers' (`__atomic_*`, `_Interlocked*`).
  Public headers wrap declarations in `extern "C"`.
- A Python tool starts with `sys.stdout.reconfigure(line_buffering=True)` (under `__main__` if
  imported), so its output reaches a file as it comes.
- Formatting: `.editorconfig` (batch files are CRLF). Allman braces. `snake_case`; library
  symbols `sr_`/`SR_`, types end in `_t`. Names are US English (`color`, `center`), comments UK
  (`colour`, `centre`).
- Single headers: `#define X_IMPLEMENTATION` in **exactly one** file of an app (`apps/shared/`'s,
  `fonts.c`, `meshes.c`). A second definition is a recurring bug.
- Fixed-width types and `bool`, never plain `short`, `int`, `long` or `unsigned` (`long` is 32
  bits on Xtensa and Windows). Locals and loop counters are 32-bit even when the value is
  smaller (both cores are 32-bit; narrower costs extensions and wraps sooner); 8- and 16-bit
  types are for storage and for draw calls' screen coordinates (`int16_t`). Per-row and
  per-pixel functions take 32-bit values, except where measured otherwise and commented in the
  code. Prefer `int32_t` for anything that meets signed arithmetic; convert a `char` to a code
  through `(uint8_t)`. `int` only where something outside our code fixes it, and in the `(int)`
  and `(unsigned)` casts for `%d` and `%u` (`int32_t` is `long` on Xtensa).
- Code works under all three pixel formats: `SR_PIXEL_XRGB8888`, `SR_PIXEL_RGB565`,
  `SR_PIXEL_RGB565_SWAPPED` (the header's default).
- Fixed point (`sr_fixed_t`, 20.12): `SR_FIXED_MUL`/`SR_FIXED_DIV` and the `SR_*_TO_FIXED` /
  `SR_FIXED_TO_*` macros, never raw `*` and `/`. No floats in hot paths and no libm anywhere in
  our code (`sr_maths_trig`, `sr_maths_reciprocal_sqrt`; a value that needs more precision takes
  its own fixed point); `SR_FLOAT_TO_FIXED` constants are fine. Derive constants from
  `SR_FIXED_SHIFT`, never hard-code it. 64-bit arithmetic is slow on the ESP32: stay in 32 bits
  where the range is known to fit. Traps that have caused bugs: a product that may overflow
  goes through `int64_t` and scales down at the end; never left-shift a negative value
  (multiply by `1 << n`); scale small interpolated values (1/z, u/z) up before interpolating, or
  adjacent triangles disagree and leave seams.
- Library memory goes through the caller's `sr_allocator_t`, never malloc/free. `assert` for
  preconditions; `snprintf`, not `sprintf`.
- Build switches (`#ifndef X` / `#define X default`) go in the configuration block at the top of
  `sr_backbuffer.h` or `sr_3d.h`, each with a Doxygen comment giving its default. Constants not
  meant to be set from outside stay plain `#define`s by their code; the compiler shims are
  together in `sr_backbuffer.h`.
- `SR_UNUSED(x)`, never `(void)x;`.
- Public API in `sr_backbuffer.h`, `sr_3d.h`, `nuklear_backbuffer.h`, `app.h` and `platform.h`
  has Doxygen comments (`///<` for members); `@param` names must match (clang checks). Every
  public `#define` needs its own comment. A macro defined in several `#if` branches is
  documented once, with `@def`, before the `#if`. Keep the docs in step with behaviour and
  each header's `@file` block a summary of everything it offers.
- API docs are written for the caller: the contract (ranges, units, what happens at the edges,
  who owns what and what must stay valid until when), not how it is done, which goes in a
  comment by the definition. Write them as a manual would: whole sentences, each with its own
  subject and verb. A function's summary starts with a verb (Returns, Writes, Computes); a
  parameter says what it is, and "optional. Pass NULL if …" where it may be NULL. Name the
  thing again rather than chaining "it", "one" and "that"; split a sentence rather than join
  clauses with colons. A diagram (`@code` ASCII) where words get long. Prose wraps at 100 columns;
  `///<` comments line up within each struct at a tab stop past its longest member.
  `lib/backbuffer/backbuffer.dox` builds the docs without warnings.
- `if (false) { ... }` blocks are deliberately disabled alternatives, kept compiling: don't
  remove them.
- Mesh and font data are generated: don't reformat or hand-edit them where they can be
  regenerated. A change to the mesh layout: see `unity_exporter/AGENTS.md`.

## API and code style

Implementation details and bug fixes need no consultation. A change to the API or to how callers
use it (new entry points, calling patterns, what a caller does each frame) starts with a design
in the conversation, with example usage before and after, built once the user has agreed it. A
`TODO_<topic>.md` agreed earlier isn't that: show the declarations and what it leaves open
(`/start`, step 6). Start from what the caller writes, and propose the end state with a
recommendation rather than the smallest step towards it.

- Code for 1.0 compiles with every 1.x: names and parameters stay, structs gain fields only at
  their end, 0 as before.
- Keep the public surface minimal: anything callers don't need is `static`. Say what became
  public when presenting a change.
- Usage is the same in every configuration (a whole-frame display and a banded one alike). If an
  app has to know a library's internals to get something right, move that into the library.
- Names say their range: `band_first_row`, `band_row_count`, `..._last_row` (inclusive), not
  `y0`/`y1` or an `end`.
- Nothing is allocated per frame: growing buffers double and keep their memory. Say how a change
  allocates when presenting it.
- No helper with one caller unless it names a real concept.
- Comments describe what the code does, checked against it.
- Formats that store or replay data allow for planned changes: text is Latin-1 now and UTF-8 is
  planned, so recorded text indexes bytes and counts glyphs.

## Keeping these notes short

Every session reads this file, and a folder's notes when it works there: each word costs tokens
on every task. Keep them to what can't be learnt faster from the code.

- **What goes in:** rules, invariants that the code doesn't enforce, traps that have caused real
  bugs or wasted real time, and where to look. **What doesn't:** how code works (its comments and
  Doxygen), what a change did or why (the commit message), history and narratives (`was`,
  `used to`, `now`), plans (issues), and measurements, except one number
  that justifies a choice someone might otherwise undo.
- **Where:** a note goes in the `AGENTS.md` of the folder it concerns; this file only takes what
  applies everywhere. A new folder that needs notes gets an `AGENTS.md` and a `CLAUDE.md` holding
  `@AGENTS.md`, and a line under Layout.
- **How:** edit the sentence that is wrong; don't append one that qualifies it. A bullet that
  needs more than about 80 words belongs in the code's comments, or is several bullets. Point to
  a file rather than restating it.
- **Budget:** this file stays under 3,000 words and each folder's under 1,250
  (`wc -w AGENTS.md */AGENTS.md */*/AGENTS.md`). A change that goes over trims in the same
  change.

## Designs and reports

- A design longer than an issue goes in `TODO_<topic>.md` at the root, linked from its issue,
  and is dropped once built.
- A final report names, in a `friction:` line, what cost over about 3 turns that a tool or note
  would have saved.

## History and commits

This repo merges the ESP32Backbuffer and SDLBackbuffer histories (cherry-picked commits appear
twice): `git log --follow` follows the moves into `platforms/`, and `--full-history` shows a
shared file's SDL side.

Commit subjects say what changed, often why. Commit and merge messages
name no issue by number, in any form (`#12`, `issue 12`, `(issues 12, 34)`); `tools/land.py`
refuses them. Older ones do, by the old tracker's numbers: `docs/issue_numbers.json` maps them
to GitHub's. A change
callers can see (the API, its behaviour or the pixels) adds a line under Unreleased in
`CHANGELOG.md`. A fix found along the way is a commit of its own.

## Maintainer's setup

The local CI (`tools/ci/`, notes in `tools/ci/AGENTS.md`) is Gitea on debian, with runners on
debian, a Windows VM, the Mac and ESP32 boards. Debian and the VM are shared (see their notes).

- **Work in a worktree of your own, always**, made by `/start` before the first edit or build:
  the main checkout may hold another agent's uncommitted work.
- **`/land`** lands finished work after the user's OK, or drops it (`--drop`); `/sync` brings
  master in. Start `/land` yourself when work is finished: it shows the merge message while CI
  runs, so that one "land it if CI passes" lands it. A session lands or drops its work, or says
  it kept it.
- **The isolation guard refuses** what it can't confine to the worktree: variables and `$(...)`
  (write paths out, `$CLAUDE_JOB_DIR` too), heredocs (`python3 -` too), multi-line `sed`,
  the word `hash` (grep `ha[s]h`), git in compound commands, `git -C` or `cd` out of it, `.git/`
  paths and relative `worktree add` paths. Use the Edit tool or a script file; git alone.
- **`tools/ci.py`** runs `build.yml` on the working tree on the local CI (8 minutes, in the
  background) and records a tree that passes. Changes that CI doesn't read
  (`tools/ci_inputs.py`: notes, most tools and comments) need no run: `tools/land.py TASK` says.
  With the local CI down, `tools/verify.sh --remote` does the same. Its push to `local` needs no
  asking. When its Windows jobs get `no runner`, restart the runners yourself
  (`tools/ci/AGENTS.md`).
- **Issues** are on GitHub, through `tools/issues.py` (`-h` has examples). Open work,
  follow-ups and decisions not to do something are issues. Search before filing. An issue takes
  every label that fits (`tools/issues.py labels`): area, platforms, kind (`performance`,
  `optional` for nice-to-haves). Milestones (`-m`): 1.0, `post-1.0` for planned later work, none
  for optional.
- An open issue has one status, its Status on the Roadmap Project, which `tools/issues.py` takes
  as a label: `status/backlog`, `ready`, `in_progress` or `blocked` (`block N --on M` when it
  waits on an issue, otherwise say on what in a comment). An issue that is one part of a larger
  one is its sub-issue (`parent`); `#N` in prose is for anything looser.
  `/start` marks it `in_progress`; `/land` closes it with a comment naming the commit. One
  decided against gets `wontdo` and the reason.
