# Profiling with probes

A probe marks a part of the code, such as drawing a band or preparing the meshes, so that you can
see how long it takes. The libraries, the platforms and the test app already have probes around the
stages of a frame, and you can add your own. Normal builds leave them all out, at no cost.

The same probes can be looked at in three ways:

| You want | Use | Where |
|---|---|---|
| Totals: how often each part ran and its mean time | [Counts](#counting), `-DSR_PROBES=1` | any platform |
| A timeline of a few seconds on a board, both cores | [A board trace](#recording-a-trace-on-a-board), `tools/board.py ENV --trace FILE.json` | ESP32-S3 |
| A live timeline of every thread | [Tracy](#tracy-on-the-desktops), `build.sh --tracy DIR` | macOS, Linux, Windows |

A timeline shows what totals hide: what runs at the same time, where one core waits for the other,
and which frame of many is slow. It also shows [what is allocated and freed](#allocations), and
when. Times that matter come from a board. A desktop runs the stages in much the same order, but its
times say nothing about the ESP32's.

- [Quick start](#quick-start)
- [Adding a probe](#adding-a-probe)
- [What the existing probes cover](#what-the-existing-probes-cover)
- [Allocations](#allocations)
- [Counting](#counting)
- [Recording a trace on a board](#recording-a-trace-on-a-board)
- [Reading a trace](#reading-a-trace)
- [Tracy on the desktops](#tracy-on-the-desktops)
- [What probes cost](#what-probes-cost)
- [Sending probes somewhere else](#sending-probes-somewhere-else)

## Quick start

Ruin Dash on a board, playing itself, recorded from 10 seconds in. Open the file it writes in
<https://ui.perfetto.dev>:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --trace ruin_dash.json \
  --trace-after 10 --flags "-DRUIN_DASH_AUTOPLAY=1 -DRUIN_DASH_SEED=1"
```

Ruin Dash on a Mac, live in Tracy's viewer, once you have
[a checkout and a viewer](#setting-tracy-up):

```bash
platforms/macos/run.sh ruin_dash --tracy ../tracy
```

## Adding a probe

Put `SR_PROBE_BEGIN(name)` and `SR_PROBE_END(name)` around the part to time, in the same block. The
name is a plain identifier, without quotes. This times Ruin Dash's animation, in `app_frame()`:

```c
SR_PROBE_BEGIN(animate);
runner_animate(seconds);
archers_animate(seconds);
SR_PROBE_END(animate);
```

Nothing has to be registered. The probe appears in the counts, in a board's trace and in Tracy the
first time it runs. It comes from `sr_backbuffer.h`, which every app here already includes.

- **Probes nest.** A probe inside another shows under it on a timeline. The outer one's time
  includes the inner one's.
- **Leaving early is safe.** A `return` or `break` between the two calls ends the probe there. The
  exception is MSVC's `cl`, which then doesn't count that run.
- **Threads are safe.** Several threads can run one probe at once, and no counts are lost.
- **A name used in two places makes two probes**, which are counted apart. A timeline gives the
  function, file and line of each.
- **Don't use probes in an interrupt handler.**
- **At most 64 are listed** (`SR_PROBES_MAX`). The counts and a board's trace leave out any probe
  that first runs after that.
- **Time stages, not pixels.** A probe around each triangle or row mostly measures itself, and
  fills a board's trace in a few frames. See [what probes cost](#what-probes-cost).

A probe added to investigate something goes when the investigation ends. One that stays should be
a stage of the frame.

The API is documented under [Probes](../lib/backbuffer/sr_backbuffer.h#Probes) in
`sr_backbuffer.h`.

## What the existing probes cover

`git grep SR_PROBE_BEGIN` lists them all.

### The frame and its display

| Probe | Where | What it times |
|---|---|---|
| `frame` | each platform's main file | One call of `app_frame()`: everything the app does in a frame. It leaves out what the platform does between frames, such as reading input and waiting for vsync. |
| `present` | `sr_display_present()` | Drawing what was put off until now, and sending the frame. On a banded display, that is every band. |
| `band_draw` | in `present`, banded displays | Drawing one band's recorded calls into its pixels. A band that hasn't changed since the last frame is skipped and has no run. |
| `band_send` | in `present`, banded displays | Handing one band to the screen. On a board this includes waiting for the previous band to finish sending, so a long one means that the panel's bus is the limit. |
| `send` | in `present`, whole-frame displays | Handing the whole frame to the screen. On a desktop this includes converting its pixels. |
| `wait` | `sr_display_wait()`, whole-frame displays with a wait function | Waiting for the last frame to finish sending. |

Every board here is banded by default, so its traces have `band_draw` and `band_send`. The desktops
draw whole frames by default and have `send`. `wait` appears only on a board built with
`-DLCD_BAND_ROWS=0`.

### 3D

| Probe | Where | What it times |
|---|---|---|
| `prepare_meshes` | `sr_3d.h` | Preparing a batch of meshes: transforming, lighting, culling and clipping them into triangles. `sr_3d_draw_mesh()` gathers meshes into batches, so a frame has fewer runs than meshes. |
| `transform_mesh_job` | in `prepare_meshes` | One job that transforms a part of a large mesh split between threads. |
| `prepare_mesh_job` | in `prepare_meshes` | One job that makes the triangles of a mesh, or of a part of a split one. |
| `draw_triangles` | `sr_3d.h` | Drawing prepared triangles. On a banded display it runs in each `band_draw` that has any. |
| `sort_triangles` | in `draw_triangles`, or just before it on whole-frame displays | Sorting the triangles into bands, once for each batch prepared. |
| `draw_band_job` | in `draw_triangles` | One job that draws the triangles of one band of rows. These are `sr_3d.h`'s own bands, which divide the drawing between threads. They are smaller than the display's. |
| `world_advance` | `sr_3d_world_advance()` | Advancing a scene graph's animations. |
| `world_draw` | `sr_3d_world_draw()` | Placing, sorting, lighting and submitting a world's nodes. The drawing itself mostly comes later, under `present`. |

### Threads, Nuklear and the rest

| Probe | Where | What it times |
|---|---|---|
| `pool_work` | each platform's thread pool | One thread's share of a parallel run, from its first job to its last. The gaps between them on a worker are time it had nothing to do. |
| `convert_job` | the desktops, in `send` | Converting some of the frame's rows to the window's pixel format. |
| `nk_build` | the test app with `-DTEST_NUKLEAR=1` | Building the Nuklear demo's interface. |
| `nk_render` | `nk_backbuffer_render()` | Drawing Nuklear's commands. On a banded display this only records them, and `band_draw` does the drawing. |
| `perf_op` | the perf suite | Each call of an entry. On a banded display it leaves out the `present` that follows. |

### What they don't cover

- An app's own work, such as its game logic, animation and layout, has no probes. It shows as time
  in `frame` with nothing under it.
- 2D drawing has none of its own. On a banded display it is in `band_draw`, less any
  `draw_triangles` there. On a whole-frame display it is in `frame`.
- Preparing sprites with `sr_3d_draw_sprites()` has none.
- No probe is per triangle or per row. For the 3D pipeline's inner costs, `-DSR_3D_PROFILE=1` builds
  count them (see [Profiling](../lib/sr_3d/sr_3d.h#Profiling) in `sr_3d.h`).

## Allocations

A board's trace and Tracy also record each block that the platform's default allocator allocates or
frees, with no probe needed. Nothing should be allocated in every frame: buffers grow for the first
few frames and then keep their memory, so a block in a later one is worth a look.

- **In a board's trace**, `allocate` and `free` are marks on the track of the core that did it,
  inside the probe that was running, with the block's size in `bytes`. The `allocated` counter is
  the total held, including what was allocated before the recording. `allocated_change` starts at 0
  with the recording, so that it shows changes too small to see in the total. `board.py` says how
  many blocks were allocated and freed.
- **In Tracy**, the `allocated` plot is the total held at the end of each frame. The `Memory usage`
  plot changes at each block, and the Memory window lists them, but both know only the blocks
  allocated since the viewer connected, so their totals can be lower.

Sizes are the heap's, which can be a little more than what was asked for. The following are left out:

- An allocator of the app's own, unless it takes its memory from the default one.
- Memory taken with `malloc()` or `new`, or by the system and its drivers.
- A board's band pixels, which come from an allocator of the display's own as the app starts.
- Allocations that failed.

## Counting

A build with `-DSR_PROBES=1` adds up each probe's runs and time. The time is in ticks of
`SR_PROBE_TICKS()`, whose rate depends on the processor:

| Processor | Ticks |
|---|---|
| ESP32-S3 | CPU cycles, 240 to a microsecond at 240 MHz |
| x86 | the time stamp counter, close to the processor's base frequency |
| 64-bit ARM | the virtual counter, such as 24 to a microsecond on an Apple silicon Mac |

### In the perf suite

The perf suite prints the counts by itself. This runs the entries whose names contain `teapot`:

```bash
tools/board.py T-Display-S3-AMOLED-touch --perf --flags "-DSR_PROBES=1 -DPERF_ONLY=teapot"
```

Under each entry comes a line for every probe that ran in it, `perf: probe NAME: N calls, M ticks
each`. `perf_op` is each call of the entry, for the others to be read against. On a board, whose
display is banded, that call only records what it draws: the drawing is in `present`, after it. Take
the entry's own time from a build without probes.

### In an app

Nothing prints the counts of other apps, so add a function that does. This one logs them every 100
frames and starts again:

```c
static void log_probes(void)
{
    static uint32_t frames = 0;
    if (++frames < 100) { return; }
    frames = 0;
    const sr_probe_t* probe;
    for (uint32_t i = 0; (probe = sr_probe(i)) != NULL; ++i)
    {
        if (probe->calls == 0) { continue; }
        char line[96];
        snprintf(line, sizeof(line), "probe: %s: %u calls, %u ticks each\n", probe->name,
            (unsigned)probe->calls, (unsigned)(probe->ticks / probe->calls));
        platform_log(line);
    }
    sr_probes_reset();
}
```

Call it first in `app_frame()`, outside your own probes and while no jobs run on the thread pool.
`frame` has already begun there, so that one run is counted in the next report instead. Then read
the lines from a board:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --grep '^probe:' \
  --flags "-DSR_PROBES=1 -DRUIN_DASH_AUTOPLAY=1"
```

```
probe: frame: 99 calls, 8530908 ticks each
probe: animate: 99 calls, 8875 ticks each
probe: prepare_meshes: 198 calls, 947039 ticks each
probe: pool_work: 2576 calls, 488093 ticks each
...
```

So a frame took 8,530,908 / 240 = 35.5 ms, and the `animate` probe from above 37 µs of it. A probe
that runs on both cores, such as `pool_work`, adds up the time of both, so its total can be more
than the frame's.

## Recording a trace on a board

`tools/board.py` builds an app with the recorder, flashes it, records a few seconds' frames,
fetches them over USB and writes them to a file. Then it flashes the normal build back.

### Setting up

You need [PlatformIO](https://platformio.org) and a board from the README's table. Tell
`board.py` which port the board is on, in a file `platformio_local.ini` at the root of the
repository (it isn't committed):

```ini
[env:T-Display-S3-AMOLED-touch]
upload_port = hwgrep://SER=98:XX:XX:XX:XX:XX
monitor_port = hwgrep://SER=98:XX:XX:XX:XX:XX
```

`SER=` is the board's USB serial number, which `~/.platformio/penv/bin/pio device list` prints. A
port's own name, such as `/dev/ttyACM0`, works too, but can change when the board is plugged in
again.

### Recording

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --trace ruin_dash.json \
  --trace-after 10 --flags "-DRUIN_DASH_AUTOPLAY=1 -DRUIN_DASH_SEED=1"
```

- The first argument is the board's env in `platformio.ini`.
- `--app` is a folder in `apps/`. Without it, you get the test app.
- `--trace` is the file to write.
- `--trace-after` is when to start, in seconds from the board's first output (2 by default). Use it
  to get past a title screen or to the busy part.
- `--flags` are the app's build flags. Ruin Dash's `AUTOPLAY` makes it play by itself, and `SEED`
  gives the same track every time, so that two traces can be compared.

It ends with a line such as this one:

```
board.py: trace: wrote ruin_dash.json, 56 frames in 2.66 s, 4768 events on the worker's core, 8192 events on the app's core, 4 blocks allocated and 4 freed; the cores' clocks agree to 0.06 us
```

You don't have to add the recorder's own flags: `--trace` does. An app needs no changes either, as
the platform does the recording.

### Getting to the part you want

An app that doesn't play by itself can be given input. The script starts when the board does, and
`--trace-after` counts from the same moment. This one starts Ruin Dash, then jumps while it records:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --trace jump.json --trace-after 5 \
  --input "wait 3000; button1 100; wait 2500; button1 100"
```

[Scripting an app](scripting.md) lists the commands, and how to keep them in a file.

To play by hand, or to record several times, leave the recording build on the board with `--keep`.
Each `--read --trace` then records the board as it is, without flashing:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --trace first.json --keep
tools/board.py T-Display-S3-AMOLED-touch --read --trace second.json --trace-after 0
```

The recording build stays on until something else is flashed.

### How much it records

A recording ends when either core has 8,192 events, or after 10 seconds. A run of a probe is two
events, and a block allocated or freed is one. Only whole frames are kept. That was 56 frames of
Ruin Dash, and is more in an app with fewer meshes. `-DTRACE_EVENTS=N` in `--flags` makes room for
more, at 8 bytes an event for each of the two cores, in PSRAM.

`board.py` reads the board for 30 seconds at most, so a late `--trace-after` needs `--seconds` too:
allow another 20 for the recording and the transfer. A board turns its panel off after 5 minutes
without input and draws no more frames, so to record later than that, add `-DIDLE_SECONDS=0` to the
flags.

### When it doesn't work

| Message | What to do |
|---|---|
| `no ports for ENV in platformio_local.ini` | Add the board's ports, as [above](#setting-up). |
| `no USB device matches ...` | The board isn't plugged in, or its serial number is wrong. |
| `no trace came` | With `--read`, the board isn't running a build that `--trace --keep` left. Otherwise the time ran out: raise `--seconds`. |
| `trace: no memory for TRACE_EVENTS` | The app leaves too little PSRAM. Lower `-DTRACE_EVENTS`. |
| `part of a frame, too long for TRACE_EVENTS or 10 seconds` | Not one frame fitted. Raise `-DTRACE_EVENTS`, or take out a probe that runs too often. |
| `trace: its times are wrong` | The cores' clocks didn't keep in step. Record again. |

The top of [`tools/board.py`](../tools/board.py) describes all of its options.

## Reading a trace

### In Perfetto

Open <https://ui.perfetto.dev> and drop the file on it. The page reads the file in your browser and
doesn't upload it.

There is a track for each core: `app` runs `app_frame()`, and `worker` helps with parallel jobs.
Probes that ran inside others are drawn under them. Zoom with `W` and `S`, and move with `A` and
`D`. Click a run for its duration and its function, file and line. Drag across the tracks to select
a stretch of time and get each probe's total in it.

This is one frame of Ruin Dash on a T-Display-S3-AMOLED-touch, 47.4 ms long:

![Perfetto showing one frame of Ruin Dash on a board. On the app core, two runs of prepare_meshes and
then present, which holds a band_draw for each band; on the worker core, pool_work under the same
stretches; below them, the allocated and allocated_change counters](profiling_perfetto.webp)

The two cores work together wherever both have a `pool_work`. The thin runs between one `band_draw`
and the next are `band_send`. The small arrow in the first `band_draw` marks a
[buffer that grew](#allocations): `sort_triangles` allocated 2,100 bytes and freed the 1,044 that
they replace. `allocated_change` steps up there, but `allocated` is too large to show it.

### In Tracy

Tracy's viewer can show a board's trace as well. Its `tracy-import-chrome`, which is
[built from the checkout](#setting-tracy-up), converts the file:

```bash
../tracy/import/build/tracy-import-chrome ruin_dash.json ruin_dash.tracy
../tracy/profiler/build/tracy-profiler ruin_dash.tracy
```

### An example

These are the main parts of the 56 frames of Ruin Dash recorded above on a
T-Display-S3-AMOLED-touch, as means for one frame:

| Probe | `app` core | `worker` core |
|---|---|---|
| `frame` | 46.7 ms | |
| `prepare_meshes` | 10.6 ms, in 2 runs | |
| `present` | 33.2 ms | |
| `band_draw` | 30.9 ms, in 9 runs | |
| `band_send` | 2.2 ms, in 9 runs | |
| `sort_triangles` | 0.4 ms | |
| `pool_work` | 36.0 ms, in 13 runs | 36.6 ms, in 13 runs |

- **Drawing is the largest part.** `band_draw` is two thirds of the frame, and nearly all of it is
  `draw_triangles` (29.9 ms). That is the place to look first, before the vertex work in
  `prepare_meshes`.
- **The screen isn't the limit.** `band_send` waits little, so the panel takes the bands about as
  fast as they are drawn.
- **The cores share the work evenly**, but the worker is idle for the 10 ms of each frame outside
  `pool_work`. That time is what only one core does: `band_send`, sorting, the game, and
  recording the frame's calls.
- **The app's own code is small.** `frame` less `prepare_meshes` and `present` leaves 2.9 ms for the
  game, its animation and everything else without a probe.

### With a script

The file is Chrome's trace format, which is JSON. Each run is a `B` event and an `E` event, with a
time `ts` in microseconds and a thread `tid`, and runs on a thread nest. This prints the time of
each probe on each core:

```python
import collections, json, sys

threads, open_runs, total = {}, collections.defaultdict(list), collections.Counter()
for event in json.load(open(sys.argv[1]))["traceEvents"]:
    thread = event["tid"]
    if event["ph"] == "M":
        threads[thread] = event["args"]["name"]
    elif event["ph"] == "B":
        open_runs[thread].append(event["ts"])
    elif event["ph"] == "E":
        total[threads[thread], event["name"]] += event["ts"] - open_runs[thread].pop()
for (thread, name), us in total.most_common():
    print(f"{thread:<8}{name:<20}{us / 1000:10.2f} ms")
```

## Tracy on the desktops

[Tracy](https://github.com/wolfpld/tracy) is a profiler with a viewer that shows an app's timeline
while it runs. A build with `--tracy DIR` compiles Tracy's client into the app and sends it every
probe. Nothing of Tracy is in this repository, and builds without `--tracy` don't change.

### Setting Tracy up

**1. Get the source**, which the build takes the client from. Beside this repository is a good
place:

```bash
git clone --branch v0.15.1 https://github.com/wolfpld/tracy ../tracy
```

**2. Get the viewer, of the same version.** The client and the viewer must speak the same version of
Tracy's protocol, or they won't connect. Either:

- Download it from [Tracy's releases](https://github.com/wolfpld/tracy/releases), which have
  one for macOS, Linux and Windows. Take the release whose tag you cloned.
- Or build it from the checkout, with [CMake](https://cmake.org) and a C++ compiler. It downloads
  some of its dependencies as it configures. On Linux it needs a few system packages, listed in the
  manual that comes with each release (`tracy.pdf`).

```bash
cd ../tracy
cmake -B profiler/build -S profiler -DCMAKE_BUILD_TYPE=Release
cmake --build profiler/build --config Release --parallel
```

The command line tools build the same way, each from its own folder: `capture` (`tracy-capture`
records without the viewer), `import` (`tracy-import-chrome` converts a board's trace) and
`csvexport` (`tracy-csvexport` prints a recording's totals).

To move to another version, check out its tag and replace the viewer too.

### Running

**1. Build and start the app** with the path of the checkout. It works for any app, in debug or
release, with the app's flags as usual:

```bash
platforms/macos/run.sh ruin_dash --tracy ../tracy -DRUIN_DASH_AUTOPLAY=1
platforms/linux/run.sh ruin_dash --tracy ../tracy -DRUIN_DASH_AUTOPLAY=1
platforms\windows\run.bat ruin_dash --tracy ..\tracy -DRUIN_DASH_AUTOPLAY=1
```

On Windows this needs clang-cl, which is the default: `cl` can't build it.

**2. Start the viewer** (`../tracy/profiler/build/tracy-profiler` if you built it). The app is in
its list of clients: click it to connect. If it isn't there, type `127.0.0.1` as the address.

**3. Look at a frame.** The strip along the top has a bar for each frame, so slow ones stand out.
Click one to go to it. Below, each thread has its own track: `Main thread` runs `app_frame()`, and
`worker 1`, `worker 2` and so on are the thread pool's. The Statistics window lists every probe's
total and mean, and Find zone shows how one probe's times are spread. You can save the recording to
a file.

This is one frame of Ruin Dash on a Mac with 12 threads:

![Tracy showing one frame of Ruin Dash on a Mac. The main thread runs prepare_meshes, draw_triangles
and present, and eleven workers run pool_work at the same time; below them, the Memory usage, CPU
usage and allocated plots](profiling_tracy.webp)

The view is zoomed in to the 0.9 ms in which the app works. The rest of the frame's 8.47 ms, to the
left, is the wait for the screen. The display isn't banded here, so `draw_triangles` comes before
`present`, not in it. Some buffers grow in this frame: `Memory usage` steps up at each block, during
the second `prepare_meshes` and the sort, and `allocated` once, at the end of the frame.

The app records only while a viewer is connected, so it can run for as long as you like before that.

### Without the viewer

`tracy-capture` records to a file, for the viewer to open later. This takes 5 seconds of an app that
is running, and prints the totals:

```bash
../tracy/capture/build/tracy-capture -a 127.0.0.1 -s 5 -o ruin_dash.tracy
../tracy/csvexport/build/tracy-csvexport ruin_dash.tracy
```

### When Tracy doesn't work

- **The app isn't in the list, or won't connect.** Check that the viewer and the checkout are the
  same version, and rebuild the app after changing the checkout.
- **Two apps with Tracy run at once.** Give one another port with `TRACY_PORT=8099` in its
  environment, and give that port to the viewer or to `tracy-capture` (`-p 8099`).
- **A firewall asks about the app, or you are on a network you don't trust.** The client announces
  itself on the local network and accepts connections from it. Build with `-DTRACY_ONLY_LOCALHOST`
  to keep it to your machine. Flags that start with `-DTRACY_` reach Tracy's client too.
- **The app exits as it starts, in a virtual machine.** Tracy needs a kind of processor clock that
  some virtual machines don't have. On Windows, build with `-DTRACY_TIMER_QPC`.

## What probes cost

| Build | One run of a probe |
|---|---|
| Normal | nothing: the probes aren't compiled |
| `--trace` on an ESP32-S3, not recording | 0.3 µs |
| `--trace` on an ESP32-S3, recording | 0.8 µs |
| `--tracy` on an Apple silicon Mac, viewer connected | about 45 ns |

The existing probes run some 60 times a core in a 3D scene's frame, which on a board adds up to
about 0.2% of it. The cost is small, but there are two things to keep in mind:

- **Compare like with like.** Probes also move code in flash, which changes the speed of some of it.
  Use a trace to find where the time goes, and measure whether a change helped in builds without
  probes: with the perf suite, or an app's frame rate (`-DREPORT_FPS=1`).
- **A probe's time includes the cost of those inside it**, so many tiny probes make the one around
  them look slow.

## Sending probes somewhere else

A build with `-DSR_PROBE_HOOKS=1` calls two functions of yours at each run of a probe, which is how
both the board's recorder and Tracy are connected. Define them to use another profiler, or in a
project of your own that has only the headers:

```c
void sr_probe_hook_begin(sr_probe_scope_t* scope)
{
    scope->hook[0] = my_profiler_begin(scope->probe->name);
}

void sr_probe_hook_end(sr_probe_scope_t* scope)
{
    my_profiler_end(scope->hook[0]);
}
```

- Both are called on the thread that runs the probe, and runs nest on each thread.
- `scope->hook` keeps two 64-bit values of yours from one call to the other.
- `scope->probe` has the name, function, file and line, which stay valid while the program runs.
- The hooks must not run probes themselves.
- It works with `-DSR_PROBES=1` or without. MSVC's `cl` can't build it.
- `--tracy` and `--trace` builds define the two functions already, so define yours only in other
  builds.

Give the switches to every file that includes the headers, not only the one with the
implementation. The two in this repository are examples:
[`desktop_tracy.c`](../platforms/desktop/desktop_tracy.c), and `trace` in
[`main_esp32.cpp`](../platforms/esp32/src/main_esp32.cpp).
