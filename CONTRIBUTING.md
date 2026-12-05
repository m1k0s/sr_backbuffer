# Contributing

Thank you for your interest in sr_backbuffer. This file says how to report a problem, how to
suggest a change and what a change has to pass before it is merged.

## Who can contribute

For now, pull requests come from **collaborators**: people the maintainer has invited to the
repository. Anyone can open an issue.

The project is working towards 1.0 and its API still moves. Taking changes only from people who
know where it is heading keeps reviews short and the design in one piece. A pull request from
outside will be closed, though an idea in it may come back as an issue. Once the API settles,
this will open up.

If you'd like to work on something, say so in an issue: that is how collaborators are found.

## Reporting a problem

Open an issue with:

- the platform (macOS, Linux, Windows, or the ESP32 board and its env in `platformio.ini`);
- the pixel format, the display's size and whether it is banded, if the problem is in what is
  drawn;
- the least code that shows it: a few lines of an app, or a scene in `apps/demo/`;
- what you expected, and what happened instead. A frame saved with `--snap FILE.png` (each
  platform's notes say how) beats a description, and a photo of a board's screen is fine.

Search the open issues first.

## Suggesting a change

Open an issue before starting on anything larger than a fix. A change to the API, or to how a
caller uses it (a new entry point, a different calling pattern, something an app does each
frame), starts with a design in the issue: the code a caller writes before the change and after
it. It is built once the design is agreed.

Some things the project keeps out, so please don't build them:

- floats in per-pixel or per-row code, and the maths library (`libm`) anywhere: the libraries are
  fixed point (`sr_fixed_t`), with their own trigonometry;
- dependencies beyond the C standard library;
- a build system other than the plain scripts in `platforms/`;
- memory not taken through the caller's `sr_allocator_t`, and allocation every frame.

## Building

The README's "Try it" section lists what each platform needs and how to build and run the apps.
You don't need an ESP32 board: the desktops build and test the same shared code, and the
maintainer runs every change on the boards. If you have one, `tools/board.py <env> --perf`
builds, flashes and times it (`-h` lists what else it does).

## What a change has to pass

- **Everything, on your machine.** On macOS or Linux, `tools/verify.sh` builds every app in
  debug and release with warnings as errors, runs the regression tests in every configuration,
  and builds every ESP32 env when PlatformIO is installed. On Windows, `tools\verify.bat` does
  the same with clang-cl and with cl.
- **The same pixels**, unless the change means to alter them. The regression tests compare a
  hash of every frame of every scene with `tools/check/golden/`. If a change alters pixels on
  purpose, look at what changed with `tools/check/regression.sh --compare`, update the hashes
  with `--update` and commit them with the change. `tools/check/README.md` has the steps.
- **Every pixel format:** `SR_PIXEL_RGB565`, `SR_PIXEL_RGB565_SWAPPED` and `SR_PIXEL_XRGB8888`.
- **Every compiler:** clang, gcc, clang-cl and cl. MSVC has no `__builtin_*` or `__attribute__`,
  so use the shims in `sr_backbuffer.h` (`SR_ALWAYS_INLINE`, `SR_CLZ32` and the rest).
- **Documentation** for anything public: a Doxygen comment that gives the caller the contract
  (ranges, units, what happens at the edges, who owns what). `lib/backbuffer/backbuffer.dox`
  builds the docs without warnings.
- **Numbers, for a performance change:** the perf suite's timings on a named board, before and
  after (`platforms/esp32/AGENTS.md`, "Measuring performance"). The desktops' timings don't
  count.

GitHub builds and tests only Linux on a pull request. The maintainer runs the other platforms
and the boards before merging.

## Style

The conventions are in [AGENTS.md](AGENTS.md), with notes for each area in the `AGENTS.md` of
its folder. They are written for people and AI coding agents alike. Its last section,
Maintainer's setup, describes the maintainer's local CI: skip it. What reviews catch most often:

- Allman braces; `.editorconfig` for the rest.
- `snake_case`, with `sr_` and `SR_` on library symbols and `_t` on types. Names in US English
  (`color`), comments in UK English (`colour`).
- Fixed-width types (`int32_t`, `uint8_t`) and `bool`, never `int`, `long` or `unsigned`. Locals
  and loop counters are 32-bit.
- Fixed point through `SR_FIXED_MUL`, `SR_FIXED_DIV` and the `SR_*_TO_FIXED` macros, never raw
  `*` and `/`. Products that could overflow go through `int64_t`.
- `SR_UNUSED(x)`, never `(void)x;`.
- `#define X_IMPLEMENTATION` in exactly one file for each single header.
- Anything a caller doesn't need is `static`.

## Commits

- A commit's subject says what changed, and usually why. `git log` has plenty of examples.
- A bug found along the way gets a commit of its own.
- A change a caller can see (the API, its behaviour or the pixels drawn) adds a line under
  Unreleased in [CHANGELOG.md](CHANGELOG.md).
- Don't refer to issues by number in commit messages.

## Generated and vendored files

- Fonts in `apps/content/fonts/` come from `tools/fonts/make_fonts.py`, and meshes in
  `apps/content/meshes/` from the Unity exporter in `mesh_3d_unity_exporter/`. Change the
  generator and regenerate them rather than editing them by hand.
- `external/Nuklear-4.13.4` is Nuklear with a few deliberate local edits. Keep changes there
  small.

## AI-assisted contributions

Welcome. `AGENTS.md` is written so that a coding agent can follow it. You are responsible for
the change as if you had written every line: you have read it, you understand it, and you have
run the checks above yourself.

Claude Code runs the hooks in `.claude/settings.json` once you trust the folder. They run
`tools/retro.py` as each session starts and ends. It writes a line about the session to
`retro.jsonl` in the git common directory: its id, transcript path, times, branch and title,
its turn and token counts, and anything it reported as friction. The file stays on your machine
and is never committed. At startup the hook may say that sessions are waiting for a retro. To
turn the hooks off, put `{"disableAllHooks": true}` in `.claude/settings.local.json`, which git
ignores.

## Licence

sr_backbuffer is under the zlib licence ([LICENSE](LICENSE)). By contributing you agree that
your contribution is under the same licence. Code or assets from elsewhere need a licence that
allows that, and a line in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
