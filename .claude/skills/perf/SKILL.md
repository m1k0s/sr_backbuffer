---
name: perf
description: Measure performance on the ESP32 boards - time the perf suite, compare a change with a revision, find what made something slower, split a function's cost, or read an app's frame rate. Use when the user types /perf, asks whether a change is faster or slower, asks to time, profile or benchmark something, or for an app's fps on a board. Performance is measured on the ESP32, never the desktops.
---

# Measure performance

The desktops' timings say nothing about the ESP32: measure on a board. How to run anything else
on one, and the boards themselves, are in `platforms/esp32/AGENTS.md`.

## Which boards

`tools/board.py ENV ...` runs on this machine's boards (the Mac's), without CI.
`tools/ci.py --perf ENV ...` and `--board ENV ...` run it, with the same arguments, on
debian's through the local CI (`tools/ci/6_hardware.md`). Neither reaches the other's boards.
A run waits while another has the board (`--no-wait`: exit 2), so flash only through
`board.py`.

## Before a run

Give the user an estimate first: each entry the change should move, now against expected (from
a cycle count or the generated code: `tools/check/codegen.py --against REV` lists the functions
and loops that differ, `--disasm FUNCTION` prints one), and how long the run takes. Compare
variants of a header with `--against` first: one whose loops are no better needs no run. Then run it
on the final code before every board run, and look at each loop it calls worse, those you didn't mean
to change too: moving code beside a pixel loop can cost it instructions and constants (3% of
`sr_draw_image`'s alpha pixmaps, for 2 of each). After the run, compare what was measured with the
estimate.

## The perf suite

`tools/board.py ENV --perf` flashes a perf build, prints one run's timings, stack use
(`perf: stack`) and heap (`perf: memory`), and flashes the normal build back.
`--flags "-DINCLUDE_MAIN -DINCLUDE_CANVAS -DINCLUDE_OVERVIEW"` gives a heavier Nuklear UI;
`apps/demo/AGENTS.md` says how to run some entries alone (`-DPERF_ONLY=`).

- **Against a baseline**: `--against REV` times REV too, in the same run, and prints each
  entry's change: the baseline, not a second run and a script. `--against-lib REV` keeps
  today's perf suite on REV's `lib/`.
- **Placement**: one build's timings repeat to a fraction of a percent, but code run from flash
  (3D prepare, Nuklear's build) moves by up to 50% (`crates 64 prepare`) when any change moves
  where it lands. Before bisecting a slowdown, run `tools/check/codegen.py --against REV` (45
  seconds, no board): when it lists no function the entry runs, the slowdown is placement. When
  it does, time with `board.py`'s `--against REV --pads 0,688,1376` (`-DPLACEMENT_PAD`): a
  change within an entry's spread is placement. A function changing size
  moves code against other code, which pads don't (`crates 64 prepare` +18%):
  `tools/check/codegen.py --sizes REV --match-addresses` (with `--flags -DPERF_ONLY=...` to time
  some entries) prints the `board.py` command that times both builds with their functions at the
  same addresses, and the functions it couldn't match (5 minutes, no board). A slowdown gone with
  it is placement; one that stays, in code it matched, is real. `--pad-function NAME=0,32,64`
  times one build at each size: an entry that moves by as much as the slowdown is placement too.
- **Heap addresses**: an entry whose data nearly fills the 64 KB data cache moves
  by several percent (`scene graph 353 nodes placed` by twofold) with where its blocks land, which
  any change to an allocation's size moves and neither pads nor matched addresses undo. Count its
  misses (`EXTMEM_DBUS_ACS_SPIRAM_MISS_CNT_REG`; clear with `EXTMEM_CACHE_ACS_CNT_CLR_REG`), or
  time it with its blocks at several offsets.
- **Earlier entries**: an entry's time can depend on which ran before it (the teapot's prepare, by
  2%). Before digging into a change that small, time both builds with the entry alone:
  `--against REV --flags -DPERF_ONLY=teapot`.
- **Struct sizes**: a field added to a struct kept per mesh or per node can push it past a cache
  line (32 bytes on the ESP32), which slows large scenes that don't use the field: 96 to 100
  bytes cost 4.6%. Fit it in spare bits or padding.
- **Probes**: to split one function's cost, put `SR_PROBE_BEGIN(x)`/`SR_PROBE_END(x)` around
  its parts and run `--perf --flags -DSR_PROBES=1`: each entry is followed by its probes' calls
  and mean cycles, the library's own among them (a frame's stages and the thread pool's jobs,
  `git grep SR_PROBE_BEGIN`). Read timings from a run without probes. Those you add are per
  investigation: remove them with it. One that stays is a stage of the frame, never per triangle
  or per row.

## A frame on a timeline

`docs/profiling.md` has what each probe covers and how to record and read a trace.

A timeline shows what runs when, on which core or thread, where one waits for another, and which
frame of many is slow: `SR_PROBES=1` gives sums, which hide all three.

- **On a board**, whose times count: `tools/board.py ENV --trace FILE.json` with any `--app`,
  `--flags` and `--input`, and `--trace-after SECONDS` to reach the part to record. It records up
  to 8192 events a core or 10 seconds, whole frames only; `-DTRACE_EVENTS=N` holds more. The user
  opens FILE in https://ui.perfetto.dev; a session reads its JSON (`B` and `E` events, `ts` in us,
  a `tid` for each core; `i` events `allocate` and `free`, and `C` for the counters `allocated` and
  `allocated_change`) with a script.
- **On a desktop**: build with `build.sh APP --trace`, then run the app with `--trace FILE.json`
  (`--trace-after`, `--trace-seconds`, and `--script` for a run that repeats). The JSON is the same,
  with a `tid` for each thread. Live: `--tracy DIR` (`docs/live_profiling.md`). The order and overlap of the
  stages are the board's, but for its bands; their times are the desktop's.

On the ESP32 a run of a probe costs 0.3 us in a `--trace` build that isn't recording and 0.8 us in
one that is: about 0.2% of a 3D scene's frame, whose stages run some 60 a core. The probes also
move code (Placement, above): read an entry's time from a build without them.

## An app's frame rate

`tools/board.py ENV --fps --app APP` times an app's frames with vsync off, which otherwise holds them
at 30 a second: the average time of a frame, and the frame rate every 2 seconds for `--seconds`
(30). `--against REV`, `--against-lib REV` and `--pads` work as with `--perf`: compare two builds
with them, not with two runs and a script. Ruin Dash, playing the same run each time:

```bash
tools/board.py ENV --fps --step 33 --app ruin_dash --seconds 45 --against master --pads 0,688,1376 \
  --flags "-DRUIN_DASH_AUTOPLAY=1 -DRUIN_DASH_SEED=1"
```

- **`--step MS`** moves the app's clock on MS a frame, so that every build draws the same frames. Use it
  whenever the app plays itself. Without it, a build draws a still stretch, whose bands are skipped, at
  hundreds of frames a second, and the average moves with where those stretches fall in the run: the
  same code twice, in Scene Raid, was 2.2% apart without it and 0.0% with it.
- `AUTOPLAY=1` plays and clears every obstacle; `SEED=1` lays the same track (`game.h`). An app that
  doesn't play itself is played by `--input SCRIPT`, without `--step`: compare the rates of the stretches
  where it moves, not the average, if it also stands still.
- `-DREPORT_FPS=1` alone prints the rate that a player sees, vsync and all.
- To choose between variants of an app's own code, draw them in turn in one build and log each
  one's time: no placement between them, and one flash.

## Report

A table of each entry that moved: before, after, change, and the estimate. Say which board and
build, and whether a change is within placement's spread. A slowdown is never optional: file
it if it isn't fixed (`performance` label).
