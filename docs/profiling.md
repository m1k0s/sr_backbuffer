# Profiling with probes

A probe marks a part of the code, such as drawing a band or preparing the meshes, so that you can
see how long it takes. The libraries, the platforms and the test app already have probes around the
stages of a frame, and you can add your own. Normal builds don't include the probes, so they cost
nothing until you turn them on.

The main way to use them is to record a trace. A trace is a timeline of a few seconds of your app,
with a track for each thread, which you open in [Perfetto](https://ui.perfetto.dev) in your browser.
You can see which parts run at the same time, where one thread waits for another, and which frames
are slower than the rest. It also shows you when [memory is allocated and freed](#allocations).

| What you want to see | What to use | Where it works |
|---|---|---|
| A timeline of a few seconds on your computer | [A desktop trace](#recording-a-trace-on-a-desktop), `build.sh --trace` | macOS, Linux, Windows |
| A timeline of a few seconds on a board, with both cores | [A board trace](#recording-a-trace-on-a-board), `tools/board.py ENV --trace FILE.json` | ESP32-S3 |
| How often each part ran, and how long it took on average | [Counts](#counting), `-DSR_PROBES=1` | All platforms |

If you would rather watch the timeline while the app runs, or send the probes to a profiler of your
own, see [Live profiling with Tracy](live_profiling.md).

If you want to know how fast something is on an ESP32, measure it on a board. A desktop goes through
much the same stages in each frame, but the time it takes tells you nothing about the time a board
would take.

- [Quick start](#quick-start)
- [Recording a trace on a desktop](#recording-a-trace-on-a-desktop)
- [Recording a trace on a board](#recording-a-trace-on-a-board)
- [Reading a trace](#reading-a-trace)
- [Adding a probe](#adding-a-probe)
- [What the existing probes cover](#what-the-existing-probes-cover)
- [Allocations](#allocations)
- [Counting](#counting)
- [What probes cost](#what-probes-cost)

## Quick start

To try this on a Mac, build Ruin Dash with `--trace`, then start it with the name of the file to
write. The build flag makes the game play by itself, and the recording starts after 10 seconds:

```bash
platforms/macos/build.sh ruin_dash --trace -DRUIN_DASH_AUTOPLAY=1
platforms/macos/build/release/ruin_dash.app/Contents/MacOS/ruin_dash --trace ruin_dash.json \
  --trace-after 10
```

To record the same thing on a board, use `tools/board.py`:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --trace ruin_dash.json \
  --trace-after 10 --flags "-DRUIN_DASH_AUTOPLAY=1 -DRUIN_DASH_SEED=1"
```

When it has finished, open `ruin_dash.json` in <https://ui.perfetto.dev>.

## Recording a trace on a desktop

**1. Build the app with `--trace`.** You can use this with any app, in debug or release, together
with your usual flags:

```bash
platforms/macos/build.sh ruin_dash --trace -DRUIN_DASH_AUTOPLAY=1
platforms/linux/build.sh ruin_dash --trace -DRUIN_DASH_AUTOPLAY=1
platforms\windows\build.bat ruin_dash --trace -DRUIN_DASH_AUTOPLAY=1
```

On Windows, use `clang-cl`, which is the default compiler. The probes can't be recorded in a build
made with `cl`.

**2. Start the program that the build made, and pass it `--trace` and a file name.** You can't use
`run.sh` or `run.bat` for this, because they pass their options to the compiler and not to the app.
[Scripting an app](scripting.md#running-a-script-on-a-desktop) lists where to find the program. On
Linux, for example:

```bash
platforms/linux/build/release/ruin_dash --trace ruin_dash.json --trace-after 10
```

The app runs as usual, makes the recording, writes the file and quits. It prints a line like this
one:

```
trace: wrote ruin_dash.json, 120 frames in 2.00 s, 22330 events on 16 threads, 7 blocks allocated and 3 freed
```

These are the options:

| Option | What it does |
|---|---|
| `--trace FILE` | Records a trace, saves it to `FILE` and quits. |
| `--trace-after N` | Sets how many seconds to wait before the recording starts, counted from the first frame. The default is 2. |
| `--trace-seconds N` | Sets how many seconds to record. The default is 2. |

Both numbers can have decimals, such as `0.5`. If you quit the app during the recording, the file
contains the frames up to that point.

### Recording a particular moment

A build with `--trace` can also run [scripts](scripting.md), so you can use one to press keys or
move the mouse for you. The script starts at the moment that `--trace-after` counts from. If
`jump.txt` is the script from [Scripting an app](scripting.md#quick-start), this command records the
jump:

```bash
platforms/linux/build/release/ruin_dash --script jump.txt --trace jump.json --trace-after 5 \
  --trace-seconds 1
```

- **The recording has the same frames every time.** A script moves the app's clock on by a 60th of a
  second in each frame, and `--trace-after` and `--trace-seconds` use that clock.
- **The times in the trace are real ones.** They show how long each part really took.
- **The app quits at the end of the script**, and not when the recording ends. If the script ends
  first, the recording ends with it.

### How much a desktop records

Each thread has room for 65,536 events. Each time a probe runs, it uses two events, and each block
of memory that is allocated or freed uses one. If a thread runs out of space, the recording stops,
and the frame that it was in is left out. The app tells you when this happens.

To make more space, build with `-DTRACE_EVENTS=N`, where `N` is the number of events for each
thread. Each event uses 16 bytes of memory. The file is much larger than that: 2 seconds of Ruin
Dash at 120 frames a second on 12 threads take 6 MB.

### Troubleshooting a desktop's recording

| Message | What to do |
|---|---|
| `--trace needs a build with build.sh's --trace` | Build the app again with `--trace`. If you have used `run.sh` or `build.sh` without it since then, it will have replaced your build. |
| `the app quit before a frame was recorded` | Use a smaller value for `--trace-after`, or a longer script. |
| `part of a frame, too long for TRACE_EVENTS` | There wasn't enough space to record a whole frame. Use a larger value for `-DTRACE_EVENTS`, or remove any probes that run very often. |
| `it stopped as a thread's TRACE_EVENTS were full` | The recording is shorter than you asked for. The frames that it has are complete. Use a larger value for `-DTRACE_EVENTS` if you need more. |

If nothing is recorded at all, check that the window is visible. An app doesn't draw while its
window is minimised or the screen is asleep, except when it runs a script.

## Recording a trace on a board

Use `tools/board.py` to record a timeline of a few seconds on a board. It builds your app with
recording turned on, flashes it to the board, makes the recording and saves it to a file on your
computer. When it has finished, it flashes the normal build of the test app back to the board.

### Setting up

You need [PlatformIO](https://platformio.org) and one of the boards listed in the README.

`board.py` also needs to know which USB port the board is connected to. Create a file called
`platformio_local.ini` in the root of the repository, with a section for your board. Git ignores
this file, so it won't be committed:

```ini
[env:T-Display-S3-AMOLED-touch]
upload_port = hwgrep://SER=98:XX:XX:XX:XX:XX
monitor_port = hwgrep://SER=98:XX:XX:XX:XX:XX
```

Replace the value after `SER=` with the USB serial number of your board. To find it, run
`~/.platformio/penv/bin/pio device list`. You can use the name of the port instead, such as
`/dev/ttyACM0`, but the name can change when you plug the board in again.

### Recording

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --trace ruin_dash.json \
  --trace-after 10 --flags "-DRUIN_DASH_AUTOPLAY=1 -DRUIN_DASH_SEED=1"
```

- The first argument is the name of the board's environment in `platformio.ini`.
- `--app` is the name of the app's folder in `apps/`. If you leave it out, you get the test app.
- `--trace` is the name of the file to save the recording to.
- `--trace-after` sets how many seconds to wait before the recording starts, counted from the first
  line that the board prints. The default is 2. Use a larger number to skip a title screen, or to
  reach a part of the app that you want to look at.
- `--flags` are extra build flags for the app. In this example, `RUIN_DASH_AUTOPLAY` makes Ruin Dash
  play by itself. `RUIN_DASH_SEED` gives you the same track every time, so that you can compare one
  recording with another.

When the recording has finished, you see a line like this one:

```
board.py: trace: wrote ruin_dash.json, 57 frames in 2.00 s, 5118 events on the worker's core, 8180 events on the app's core, 4 blocks allocated and 4 freed; the cores' clocks agree to 0.06 us
```

You don't have to change the app. The platform makes the recording, and `--trace` adds the build
flags that it needs.

### Getting to the part you want

Most apps can't play by themselves, but you can use `--input` to press buttons or touch the screen
for you. The input starts when the board prints its first line, which is also the moment that
`--trace-after` counts from. This example starts a game of Ruin Dash, and makes the character jump
during the recording:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --trace jump.json --trace-after 5 \
  --input "wait 3000; button1 100; wait 2500; button1 100"
```

See [Scripting an app](scripting.md) for the full list of commands, and for how to save them in a
file.

If you would rather control the app yourself, or make several recordings, add `--keep` to leave the
app on the board. You can then use `--read --trace` to make each new recording without flashing the
board again:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --trace first.json --keep
tools/board.py T-Display-S3-AMOLED-touch --read --trace second.json --trace-after 0
```

The app stays on the board until you flash something else.

### How much it records

A recording can last for up to 10 seconds, but it stops sooner if it runs out of space. There is
room for 8,192 events on each core. Each time a probe runs, it uses two events, and each block of
memory that is allocated or freed uses one. If the recording stops in the middle of a frame, that
frame is left out.

For Ruin Dash, this is enough for 57 frames. Simpler apps use fewer events in each frame, so you can
record more of them. To make more space, add `-DTRACE_EVENTS=N` to `--flags`, where `N` is the
number of events for each core. Each event uses 8 bytes of PSRAM on each core.

If you want to start the recording later, there are two time limits to know about:

- `board.py` stops after 30 seconds. If you use a large value for `--trace-after`, add `--seconds`
  as well. Set it to at least 20 seconds more than `--trace-after`, to leave time for making the
  recording and copying it to your computer.
- A board turns its screen off and stops drawing after 5 minutes without any input. To record later
  than that, add `-DIDLE_SECONDS=0` to `--flags`.

### Troubleshooting a recording

| Message | What to do |
|---|---|
| `no ports for ENV in platformio_local.ini` | Add the board to that file, as described in [Setting up](#setting-up). |
| `no USB device matches ...` | Check that the board is plugged in, and that its serial number is right in `platformio_local.ini`. |
| `no trace came` | If you used `--read`, the app on the board can't make recordings. Run `board.py` with `--trace` and `--keep` first. Otherwise, there wasn't enough time, so use a larger value for `--seconds`. |
| `trace: no memory for TRACE_EVENTS` | The app doesn't leave enough PSRAM for the recording. Use a smaller value for `-DTRACE_EVENTS`. |
| `part of a frame, too long for TRACE_EVENTS or 10 seconds` | There wasn't enough space to record a whole frame. Use a larger value for `-DTRACE_EVENTS`, or remove any probes that run very often. |
| `trace: its times are wrong` | The clocks of the two cores didn't match. Make the recording again. |

For a description of every option, see the comment at the top of
[`tools/board.py`](../tools/board.py).

## Reading a trace

### In Perfetto

Open <https://ui.perfetto.dev> and drag your file onto the page. The file isn't uploaded: it stays
in your browser.

There is a track for each thread. The `app` track runs `app_frame()`, and the others help with work
that can be done in parallel. A board has one other, `worker`, on its second core. A desktop has
`worker 1`, `worker 2` and so on. When one probe runs inside another, it appears below it.

- Press `W` and `S` to zoom in and out, and `A` and `D` to move left and right.
- Click a probe to see how long it took, and which function, file and line it is in.
- Drag across the tracks to select a period of time, and see the total for each probe in that
  period.

This is one frame of Ruin Dash on a T-Display-S3-AMOLED-touch. The frame took 34.4 ms:

![Perfetto showing one frame of Ruin Dash on a board. On the app core, present holds a band_draw for
each band, and the first of them holds two runs of prepare_meshes; on the worker core, pool_work
under the same stretches; below them, the allocated and allocated_change
counters](profiling_perfetto.webp)

The first `band_draw` is much longer than the others, because the meshes for the whole frame are
prepared inside it. Both cores are busy wherever you see `pool_work` on both tracks. The thin bars
between one `band_draw` and the next are `band_send`.

The small arrow in the first `band_draw` shows that a [buffer grew](#allocations) there. The
`sort_triangles` probe was running, and the code allocated 2,100 bytes to replace a buffer of 1,044
bytes. You can see the change as a step in `allocated_change`. It is too small to see in
`allocated`.

A trace from a desktop looks a little different. Desktops draw whole frames by default, so
`prepare_meshes` and `draw_triangles` come before `present` instead of inside it, and there is a gap
after each `frame` where the app waits for the screen.

### An example

This table shows the main probes from a recording of 57 frames of Ruin Dash on a
T-Display-S3-AMOLED-touch. The times are the average for one frame. The time of each probe includes
the probes that run inside it, so `prepare_meshes` and `draw_triangles` are both part of
`band_draw`, which is part of `present`:

| Probe | `app` core | `worker` core |
|---|---|---|
| `frame` | 34.2 ms | |
| `present` | 32.2 ms | |
| `band_draw` | 30.1 ms (runs 9 times) | |
| `prepare_meshes` | 11.0 ms (runs 2 times) | |
| `draw_triangles` | 17.1 ms (runs 9 times) | |
| `sort_triangles` | 0.3 ms | |
| `band_send` | 2.0 ms (runs 9 times) | |
| `pool_work` | 25.5 ms (runs 13 times) | 24.2 ms (runs 13 times) |

Here is what you can learn from these numbers:

- **Drawing triangles takes the most time.** `draw_triangles` is half of the frame, and
  `prepare_meshes` is another third. If you wanted to make the game faster, you would start with
  `draw_triangles`, and look at `prepare_meshes` afterwards.
- **Sending pixels to the screen isn't the problem.** `band_send` takes very little time, which
  means that the panel accepts the bands about as fast as the board can draw them.
- **The two cores share the work evenly, but the worker isn't always busy.** It has nothing to do
  for about 10 ms of each frame. During that time, the `app` core does the work that can't be split,
  such as sending bands, sorting triangles, running the game and recording the drawing calls.
- **The game's own code takes very little time.** If you subtract `present` from `frame`, 2.0 ms are
  left. That includes the game logic, the animation, recording the drawing calls and everything else
  that the app does before `present`.

### In a program of your own

A trace is a JSON file in Chrome's trace format, so you can also read it with a program. Each
time a probe runs, there is a `B` event where it begins and an `E` event where it ends. In each
event, `ts` is the time in microseconds and `tid` is the thread. This Python program prints the
total time of each probe on each thread. It works for boards and desktops:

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

## Adding a probe

Put `SR_PROBE_BEGIN(name)` and `SR_PROBE_END(name)` around the code that you want to time. Both must
be in the same block. The name is a plain identifier, without quotes. For example, this times the
animation in Ruin Dash's `app_frame()`:

```c
SR_PROBE_BEGIN(animate);
runner_animate(seconds);
archers_animate(seconds);
SR_PROBE_END(animate);
```

You don't have to register the probe anywhere. It appears in the results the first time that it
runs. The macros are in `sr_backbuffer.h`, which every app in this repository already includes.

- **You can put one probe inside another.** The inner probe appears below the outer one on a
  timeline, and the outer probe's time includes the inner probe's.
- **You can leave the block early.** If there is a `return` or a `break` between the two macros, the
  probe ends there. If you build with MSVC's `cl`, a probe that ends this way isn't counted.
- **You can use probes on any thread.** Several threads can run the same probe at the same time.
- **Each place in the code is a separate probe**, even if two of them have the same name. A timeline
  shows the function, file and line of each one, so that you can tell them apart.
- **Don't use probes in an interrupt handler.**
- **Don't use more than 64 probes in one app.** After the first 64, any others are missing from the
  counts and from traces. You can change the limit with `SR_PROBES_MAX`.
- **Don't time very small pieces of code**, such as drawing one triangle or one row. The probe
  itself would take up much of the time that you measure, and a trace would be full after a few
  frames. See [What probes cost](#what-probes-cost).

If you add probes to investigate a problem, remove them when you have finished. The probes that stay
in the code should each time a whole stage of the frame.

The API is documented under [Probes](../lib/backbuffer/sr_backbuffer.h#Probes) in
`sr_backbuffer.h`.

## What the existing probes cover

The tables below describe the main ones. To list every probe, run `git grep SR_PROBE_BEGIN`.

### The frame and its display

| Probe | Where | What it times |
|---|---|---|
| `frame` | each platform's main file | One call of `app_frame()`, which is everything that the app does in a frame. This doesn't include what the platform does between frames, such as reading input and waiting for vsync. |
| `present` | `sr_display_present()` | Finishing the frame and sending it to the screen. On a banded display, this includes drawing every band. |
| `band_draw` | in `present`, banded displays | Drawing the pixels of one band. If a band hasn't changed since the last frame, it isn't drawn again and the probe doesn't run. If it turns out that no mesh is in the band after all, the probe runs only for a moment, and no `band_send` follows it. |
| `band_send` | in `present`, banded displays | Handing one band to the screen. On a board, this includes waiting until the previous band has been sent. If this probe takes a long time, the connection to the panel is what limits your frame rate. |
| `send` | in `present`, whole-frame displays | Handing the whole frame to the screen. On a desktop, this includes converting the pixels to the format of the window. |
| `wait` | `sr_display_wait()`, whole-frame displays with a wait function | Waiting until the previous frame has been sent. |

Which of these you see depends on how the display is set up. The boards draw in bands by default, so
their traces contain `band_draw` and `band_send`. The desktops draw whole frames by default, so they
have `send` instead. You only see `wait` on a board, in an app built with `-DSR_ESP32_BAND_ROWS=1024`.

### 3D

| Probe | Where | What it times |
|---|---|---|
| `prepare_meshes` | `sr_3d.h` | Preparing a batch of meshes: transforming, lighting, culling and clipping them into triangles. `sr_3d_draw_mesh()` collects meshes into batches, so this probe runs fewer times than there are meshes. On a banded display, this runs inside the first `band_draw`, and prepares only what can be seen in the bands that are drawn. |
| `transform_mesh_job` | in `prepare_meshes` | One job that transforms part of a large mesh. Large meshes are split between threads. |
| `prepare_mesh_job` | in `prepare_meshes` | One job that makes the triangles of a mesh, or of part of a large mesh. |
| `draw_triangles` | `sr_3d.h` | Drawing prepared triangles. On a banded display, this runs inside `band_draw`, for each band that contains triangles. |
| `sort_triangles` | in `draw_triangles`, or just before it on whole-frame displays | Sorting the triangles into bands, once for each batch prepared. |
| `draw_band_job` | in `draw_triangles` | One job that draws the triangles of one band of rows. These are `sr_3d.h`'s own bands, which divide the drawing between threads. They are smaller than the bands of the display. |
| `world_advance` | `sr_3d_world_advance()` | Advancing a scene graph's animations. |
| `world_draw` | `sr_3d_world_draw()` | Placing, sorting and lighting the nodes of a world, and submitting them for drawing. Most of the drawing happens later, in `present`. |

### Threads, Nuklear and the rest

| Probe | Where | What it times |
|---|---|---|
| `pool_work` | each platform's thread pool | The time that one thread spends on a set of parallel jobs, from its first job to its last. If there are gaps between these on a worker thread, the thread had nothing to do. |
| `convert_job` | the desktops, in `send` | Converting some rows of the frame to the pixel format of the window. |
| `nk_build` | the test app with `-DTEST_NUKLEAR=1` | Building the Nuklear demo's interface. |
| `nk_render` | `nk_backbuffer_render()` | Drawing Nuklear's commands. On a banded display, this only records the commands, and the drawing happens in `band_draw`. |
| `perf_op` | the perf suite | One call of the code that a perf suite entry measures. On a banded display, this doesn't include the `present` that follows. |

### What the existing probes don't cover

- **Your app's own code.** Game logic, animation and layout have no probes unless you add them. The
  time they take appears as part of `frame`, with nothing below it.
- **2D drawing.** There is no separate probe for this. On a banded display, 2D drawing is in the
  part of `band_draw` that isn't in `prepare_meshes` or `draw_triangles`. On a display that draws
  whole frames, it is part of `frame`.
- **Preparing sprites** with `sr_3d_draw_sprites()`.
- **Individual triangles and rows.** If you need this much detail for 3D drawing, build with
  `-DSR_3D_PROFILE=1`, which counts the time spent inside the 3D pipeline (see
  [Profiling](../lib/sr_3d/sr_3d.h#Profiling) in `sr_3d.h`).

## Allocations

A trace also shows you when memory is allocated and freed. You don't need to add any probes for
this. It records every block that comes from the platform's default allocator.

An app shouldn't allocate memory in every frame. Buffers usually grow during the first few frames
and then stay the same size, so if you see an allocation later than that, find out what caused it.

Each allocation appears as an `allocate` or a `free` mark on the timeline,
inside the probe that was running at the time. Click a mark to see the size of the block in `bytes`.
There are also two counters:

- `allocated` is the total amount of memory in use, including any that was allocated before the
  recording started.
- `allocated_change` is how much that total has changed since the recording started. Use this one to
  see small changes, which are hard to make out in the total.

When the recording has finished, you also see the number of blocks that were allocated and freed.

The sizes come from the heap and can be slightly larger than the size that the code asked for. These
allocations don't appear at all:

- Memory from an allocator that the app provides, unless that allocator gets its memory from the
  default one. See [Using your own allocator](#using-your-own-allocator).
- Memory allocated with `malloc()` or `new`, or by the system and its drivers.
- The pixels of a board's bands. The display allocates these separately when the app starts.
- Allocations that failed.

### Using your own allocator

If your app has its own allocator, you can still see its memory in a trace. To do this, get the
memory from the platform's default allocator, which is in `config->allocator` when the platform
calls `app_configure()`. Keep a copy of it before you replace it with your own:

```c
static sr_allocator_t platform_allocator;

static void* app_allocate(sr_handle_t data, size_t size)
{
    SR_UNUSED(data);
    SR_PROBE_BEGIN(app_allocate);
    void* block = platform_allocator.allocate(platform_allocator.data, size);
    SR_PROBE_END(app_allocate);
    return block;
}

void app_configure(app_config_t* config)
{
    platform_allocator = config->allocator;
    config->allocator.allocate = &app_allocate;
}
```

This example only replaces `allocate`, so the platform's own functions still free the memory and
report how much is in use. If your allocator returns anything other than the platform's own blocks,
you need to replace `free` and `usage` as well.

How much you can see depends on what your allocator does:

| What your allocator does | What you see |
|---|---|
| It passes each request on to the platform's allocator, as in the example. | Every block. |
| It allocates a large block and divides it into smaller pieces, like an arena or a pool. | Only the large blocks. The smaller pieces don't appear. |
| It gets its memory from somewhere else, such as `malloc()` or a static array. | Nothing. |

The probe in the example is optional. It shows you when your allocator runs and how long it takes.
This is especially useful for an arena or a pool, because it is the only sign of the smaller
allocations. If your allocator runs very often, the probe can fill a trace quickly.

## Counting

If you build with `-DSR_PROBES=1`, the app counts how many times each probe runs and adds up the
time it takes. Times are measured in ticks, and the length of a tick depends on the processor:

| Processor | Ticks |
|---|---|
| ESP32-S3 | CPU cycles. There are 240 in a microsecond at 240 MHz. |
| x86 | The time stamp counter, which runs at close to the processor's base frequency. |
| 64-bit ARM | The virtual counter. There are 24 ticks in a microsecond on a Mac with Apple silicon. |

### In the perf suite

The perf suite prints the counts for you. This command runs the entries that have `teapot` in their
names:

```bash
tools/board.py T-Display-S3-AMOLED-touch --perf --flags "-DSR_PROBES=1 -DPERF_ONLY=teapot"
```

Below each entry, there is a line for every probe that ran, in the form
`perf: probe NAME: N calls, M ticks each`. The `perf_op` probe times the whole call that the entry
measures, so you can compare the other probes with it. Boards draw in bands, so on a board `perf_op`
only includes the time taken to record the drawing calls. The drawing itself happens afterwards, in
`present`.

Probes make the code slightly slower. When you want the time of the entry itself, use a build
without them.

### In an app

Other apps don't print the counts, so you need to add a function that does. This one prints them
every 100 frames and then sets them back to zero:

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

Call the function at the start of `app_frame()`. It must be outside your own probes, and no jobs may
be running on the thread pool. The `frame` probe is still running at this point, so the current
frame is counted in the next report.

You can then read the results from a board:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --grep '^probe:' \
  --flags "-DSR_PROBES=1 -DRUIN_DASH_AUTOPLAY=1"
```

```
probe: frame: 99 calls, 6193290 ticks each
probe: animate: 99 calls, 8332 ticks each
probe: present: 99 calls, 5796214 ticks each
probe: band_draw: 860 calls, 608835 ticks each
probe: prepare_meshes: 198 calls, 963772 ticks each
probe: pool_work: 2512 calls, 324909 ticks each
...
```

A board has 240 ticks in a microsecond, so in this example a frame took 6,193,290 / 240 = 25,805 µs,
or about 25.8 ms. The `animate` probe that we added earlier took 35 µs of that.

Some probes, such as `pool_work`, run on both cores at the same time. Their times are added
together, so the total can be longer than the frame.

## What probes cost

| Build | Time added each time a probe runs |
|---|---|
| Normal | None, because the probes aren't compiled |
| `--trace` on an ESP32-S3, not recording | 0.3 µs |
| `--trace` on an ESP32-S3, recording | 0.8 µs |
| `--trace` on an Apple silicon Mac, not recording | about 3 ns |
| `--trace` on an Apple silicon Mac, recording | about 25 ns |
| `--tracy` on an Apple silicon Mac, viewer connected | about 45 ns |

In a typical 3D scene, the existing probes run about 60 times on each core in every frame. On a
board, this adds about 0.2% to the time of the frame. That is a small cost, but there are two things
to keep in mind:

- **Use builds without probes to check whether a change made your app faster.** Adding probes moves
  other code to different places in flash memory, which can make some of it faster or slower. Use a
  trace to find out where the time goes. To compare two versions, use the perf suite, or build with
  `-DREPORT_FPS=1` to print the frame rate.
- **The time of a probe includes the cost of any probes inside it.** If you put a lot of small
  probes inside a larger one, the larger one looks slower than it really is.
