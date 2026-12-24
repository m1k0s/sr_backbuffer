# Live profiling with Tracy

You can watch the timeline of a desktop app while it runs, in a profiler called
[Tracy](https://github.com/wolfpld/tracy). It shows the same [probes](profiling.md) as a trace does,
but you don't have to choose the moment to record: you can leave the app running, and look back when
something slow happens. It works on macOS, Linux and Windows.

Tracy needs some setting up. If a recording of a few seconds is enough, [record a
trace](profiling.md#recording-a-trace-on-a-desktop) instead.

To use Tracy, build your app with `--tracy DIR`, where `DIR` is the folder that contains Tracy's
source code. The build adds Tracy's client to the app, which sends every probe to the viewer. This
repository doesn't include Tracy, so you need to download it yourself. A build can have `--tracy` or
`--trace`, but not both.

- [Setting Tracy up](#setting-tracy-up)
- [Running](#running)
- [Without the viewer](#without-the-viewer)
- [Opening a trace in Tracy](#opening-a-trace-in-tracy)
- [Troubleshooting Tracy](#troubleshooting-tracy)
- [Using another profiler](#using-another-profiler)

## Setting Tracy up

**1. Download the source code.** The build needs it for Tracy's client. We suggest that you put it
next to this repository:

```bash
git clone --branch v0.15.1 https://github.com/wolfpld/tracy ../tracy
```

**2. Get the viewer.** It must be the same version as the source code, or the app and the viewer
won't be able to connect. There are two ways to get it:

- Download it from [Tracy's releases](https://github.com/wolfpld/tracy/releases). There are versions
  for macOS, Linux and Windows. Choose the release with the same version number as the source code,
  which is `v0.15.1` in the command above.
- Build it from the source code. You need [CMake](https://cmake.org), a C++ compiler and an internet
  connection, because the build downloads some other libraries. On Linux, you also need a few system
  packages, which are listed in the manual that comes with each release (`tracy.pdf`).

These commands build the viewer:

```bash
cd ../tracy
cmake -B profiler/build -S profiler -DCMAKE_BUILD_TYPE=Release
cmake --build profiler/build --config Release --parallel
```

Tracy also has some command line tools. You can build each one in the same way, by replacing
`profiler` with the name of its folder:

| Folder | Tool | What it does |
|---|---|---|
| `capture` | `tracy-capture` | Makes a recording without the viewer. |
| `import` | `tracy-import-chrome` | [Converts a trace](#opening-a-trace-in-tracy) from a board or a desktop, so that you can open it in the viewer. |
| `csvexport` | `tracy-csvexport` | Prints the totals from a recording. |

If you change to another version of Tracy later, remember to update both the source code and the
viewer.

## Running

**1. Build and start the app.** After `--tracy`, give the path to Tracy's source code. You can use
this with any app, in debug or release, together with your usual flags:

```bash
platforms/macos/run.sh ruin_dash --tracy ../tracy -DRUIN_DASH_AUTOPLAY=1
platforms/linux/run.sh ruin_dash --tracy ../tracy -DRUIN_DASH_AUTOPLAY=1
platforms\windows\run.bat ruin_dash --tracy ..\tracy -DRUIN_DASH_AUTOPLAY=1
```

On Windows, use `clang-cl`, which is the default compiler. Tracy's client doesn't build with `cl`.

**2. Start the viewer.** If you built it yourself, it is `../tracy/profiler/build/tracy-profiler`.
Your app should appear in the list of clients, and you can click it to connect. If the app isn't in
the list, enter `127.0.0.1` as the address.

**3. Look at a frame.** The strip along the top has a bar for each frame, which makes it easy to
spot the slow ones. Click a bar to go to that frame. Below the strip, each thread has its own track.
`Main thread` runs `app_frame()`, and `worker 1`, `worker 2` and so on are the threads of the thread
pool.

Two other windows are useful here. Statistics lists the total and average time of every probe. Find
zone shows how the times of a single probe vary. You can also save the recording to a file.

This is one frame of Ruin Dash on a Mac with 12 threads:

![Tracy showing one frame of Ruin Dash on a Mac. The main thread runs prepare_meshes, draw_triangles
and present, and eleven workers run pool_work at the same time; below them, the Memory usage, CPU
usage and allocated plots](profiling_tracy.webp)

The whole frame is 8.47 ms long, but the app is only busy for 0.9 ms of it, which is the part shown
here. The rest of the frame is to the left, where the app waits for the screen. This display draws
whole frames, so `draw_triangles` comes before `present` instead of inside it.

Some buffers grow in this frame. The `Memory usage` plot goes up with each allocation, during the
second `prepare_meshes` and while the triangles are sorted. The `allocated` plot goes up once, at
the end of the frame.

### Allocations

Tracy shows the blocks of memory that come from the platform's default allocator, as [a trace
does](profiling.md#allocations). The `allocated` plot shows the total amount of memory in use at the
end of each frame. The `Memory usage` plot changes with every allocation, and the Memory window
lists the blocks. These two only include memory that was allocated after the viewer connected, so
they can show less than the `allocated` plot.

### When it records

The app only records while a viewer is connected. You can leave it running for as long as you like
before you connect.

## Without the viewer

You can use `tracy-capture` to save a recording to a file, and open it in the viewer later. Start
your app first. These commands record it for 5 seconds and then print the totals:

```bash
../tracy/capture/build/tracy-capture -a 127.0.0.1 -s 5 -o ruin_dash.tracy
../tracy/csvexport/build/tracy-csvexport ruin_dash.tracy
```

## Opening a trace in Tracy

You can also look at a [trace](profiling.md), from a board or a desktop, in Tracy's viewer. First
convert the file with `tracy-import-chrome`, one of the tools that you can
[build with Tracy](#setting-tracy-up):

```bash
../tracy/import/build/tracy-import-chrome ruin_dash.json ruin_dash.tracy
../tracy/profiler/build/tracy-profiler ruin_dash.tracy
```

## Troubleshooting Tracy

- **The app isn't in the list, or the viewer can't connect to it.** Check that the viewer and the
  source code are the same version. If you have changed the version of the source code, build the
  app again.
- **You want to run two apps with Tracy at the same time.** Each one needs its own port. Set the
  environment variable `TRACY_PORT=8099` for one of the apps, then use the same port number in the
  viewer, or with `tracy-capture -p 8099`.
- **Your firewall asks about the app, or you don't trust the network that you are on.** Tracy's
  client announces itself on the local network and accepts connections from other computers. Build
  the app with `-DTRACY_ONLY_LOCALHOST` to accept connections only from your own computer. Any flag
  that starts with `-DTRACY_` is passed on to Tracy's client.
- **The app quits as soon as it starts in a virtual machine.** Tracy needs a processor clock that
  some virtual machines don't provide. On Windows, you can build with `-DTRACY_TIMER_QPC` to use a
  different clock.

## Using another profiler

You can also send the probes to a different profiler. This is useful if you have a favourite one, or
if you use only the library headers in your own project. Build with `-DSR_PROBE_HOOKS=1` and define
two functions. The library calls the first one each time a probe begins, and the second one each
time a probe ends:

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

- Both functions are called on the thread that runs the probe. If one probe is inside another, the
  inner one ends before the outer one.
- `scope->hook` has room for two 64-bit values. Use it to save anything in the first function that
  you need in the second.
- `scope->probe` contains the name, function, file and line of the probe. These stay valid for as
  long as the program is running.
- Don't use probes inside these functions.
- You can use `-DSR_PROBE_HOOKS=1` on its own, or together with `-DSR_PROBES=1`. It doesn't work
  with MSVC's `cl`.
- Builds with `--tracy` or `--trace` already define these functions, so leave yours out of those
  builds.

Use the same flags for every file that includes the headers, and not only for the file that contains
the implementation.

### Tracy as an example

The connection to Tracy works this way, so you can use it as an example. It is all in
[`desktop_tracy.c`](../platforms/desktop/desktop_tracy.c):

- **Zones.** `sr_probe_hook_begin()` starts one of Tracy's zones and keeps its context in
  `scope->hook`, and `sr_probe_hook_end()` ends it. Tracy needs the source location of a zone to
  stay at the same address, so the first run of each probe fills in a location, which is found again
  by `scope->probe->index`.
- **Frames.** The hooks don't know where a frame ends. The platform calls
  `desktop_profiler_frame()` after each one.
- **Thread names.** The app's thread and each thread of the pool call `desktop_profiler_thread()` as
  they start.
- **Allocations.** The default allocator calls `desktop_profiler_allocated()` and
  `desktop_profiler_freed()` with each block and its size.

These four functions are declared in
[`platform_desktop.h`](../platforms/desktop/platform_desktop.h). To connect another profiler to the
desktops, write a file like this one and define the same functions in it. The recorder of the
desktops' traces, [`desktop_trace.c`](../platforms/desktop/desktop_trace.c), is a second example.
The one for boards is `trace` in [`main_esp32.cpp`](../platforms/esp32/src/main_esp32.cpp).
