# platforms/esp32

Boards and their drivers are described where they're set up: each env in `platformio.ini`,
each board's block in `src/config.h`, each driver in `lib/`. A panel's pins are in its driver,
written for one board's wiring.

## ESP-IDF, not Arduino

- Code here uses ESP-IDF's APIs, never Arduino's (`Arduino.h`, `Serial`, `Wire`, `millis` and
  the rest), so that it builds on plain ESP-IDF: `tools/check/arduino.sh` fails on them.
- I2C devices share one bus through `lib/i2c_bus`: an image can't mix I2C drivers.

## Boards

- `T-Display-S3-AMOLED-touch` is the timing reference. `T-Display-S3-AMOLED` (no touch)
  builds V1 and V2 alike, and is untried on V2; `platformio_local.ini` names the V1 board
  `-V1`, extending it.
- `Waveshare-S3-Touch-AMOLED` works on V1 (SH8601) and V2 (CO5300, same driver at a 16-column
  offset), found at start-up; `platformio_local.ini` names each board in an env extending it
  (`-V1`, `-V2`, as `.zed/tasks.json` does). Don't pulse the TCA9554 expander's pins as
  Waveshare's Arduino examples do: on V1 it kept the panel dark (as does an X offset of 16).
  Upload resets the board.
- Their landscape is column windows (`lcd_columns_begin` in `lcd_sh8601.cpp`): the CO5300
  ignores a 1-column window and the SH8601 loses pixels of narrow windows at 80 MHz. A stale or
  partial picture there is the panel, not the drawing: check with a band of solid colours sent
  from `lcd_display_send`, and something moving beside it to see the board is running.
  Waveshare's examples and notes are in `~/Personal/ESP32-S3-Touch-AMOLED-1.8`, LilyGO's
  T-Display-S3 ones in `~/Personal/T-Display-S3`.
- Ports: `platformio_local.ini` (gitignored) pins each env to a board as
  `hwgrep://SER=<USB serial>`; never commit serial numbers. `tools/boards.py` lists each board's
  machine, port and user (`--local`: this machine's).
- Idle (`IDLE_SECONDS`), a board prints nothing until pressed: a longer read with no input needs
  `-DIDLE_SECONDS=0`. Never deep or light sleep: both stop the USB port (then only BOOT and
  RST can flash it).
- Two `pio run`s at once can fail each other (`pioarduino-build.py.esp32s3: No such file or
  directory`): build envs in one `pio run`.

## Measuring performance

`tools/board.py <env> --perf` flashes a perf build to a board on this machine, prints one run's
timings, stack use (`perf: stack`) and heap (`perf: memory`), and flashes the normal build
back. `--flags "-DINCLUDE_MAIN -DINCLUDE_CANVAS -DINCLUDE_OVERVIEW"` gives a heavier Nuklear UI;
`--against REV` times REV too, in the same run, and prints each entry's change: the baseline,
not a second run and a script; `--against-lib REV` keeps today's perf suite on REV's `lib/`.
One build's timings repeat to a fraction of a percent, but code run from flash (3D prepare,
Nuklear's build) moves by up to 50% (`crates 64 prepare`) when any change moves where it lands:
before bisecting a slowdown, time with `--against REV --pads 0,688,1376` (`-DPLACEMENT_PAD`);
a change within an entry's spread is placement. A function changing size moves code against
other code, which pads don't (`crates 64 prepare` +18%): pad it back with never-run `.fill`.
To split one function's cost, put `SR_PROBE_BEGIN(x)`/`SR_PROBE_END(x)` around its parts and
run `--perf --flags -DSR_PROBES=1`: each entry is followed by its probes' calls and mean cycles.
Probes are per investigation: remove them with it, or keep one only with a comment naming the
question it answers. Read timings from a run without probes.

Any other output goes the same way (`tools/board.py <env>` with `--app`, `--rev`, `--flags`,
`--grep`, `--seconds`): `-DREPORT_STACK=1` prints both threads' stack use every 2 seconds (read
20 s or more: the 3D scene's worker peaked after 14). `--snap shot.png` saves a frame as a PNG.
`--input "wait 2000; right 5000; touch 100 80 600"` presses keys and touches the screen
(`board.py`'s header): reproduce an input bug with it, and check a fix the same way, before
asking the user to press anything. `-DREPORT_INPUT=1` prints every event the app is given
(`input: ...`, `report_input.h`), on the desktops too.
A run waits while another has the board (`--no-wait`: exit 2), so flash only through `board.py`.

### An app's frame rate

`-DREPORT_FPS=1` prints `fps: N.N` every 2 seconds. Ruin Dash, playing the same run each time:

```bash
tools/board.py <env> --app ruin_dash --seconds 45 --grep '^fps:' \
  --flags "-DREPORT_FPS=1 -DRUIN_DASH_AUTOPLAY=1 -DRUIN_DASH_SEED=1 -DIDLE_SECONDS=0"
```

- `AUTOPLAY=1` plays and clears every obstacle; `SEED=1` lays the same track (`game.h`).
- The first line counts boot and the title, and the game speeds up: compare same-length reads
  line by line, two builds on one board (the old with `--rev`), each at `-DPLACEMENT_PAD=0`,
  `688` and `1376` (`--pads` is `--perf`'s only).

## Memory

Every board is banded (`LCD_BAND_ROWS` in `platformio.ini` says why). `malloc`s up to 4 KB go
to internal RAM first, so it fills whatever the build: compare the largest block before the
display (`-DREPORT_MEMORY=1`). A whole frame (`LCD_BAND_ROWS=0` through `--flags`, which
override the env's own) nearly fills the T-Display-S3-AMOLED's internal RAM (257,280 bytes,
13 KB left).

- The platform's allocator (`default_allocate`) leaves `INTERNAL_RAM_RESERVE` free for ESP-IDF
  and the drivers; apps use it rather than `malloc`.
- `NDEBUG` (`platformio.ini`) makes `assert` and `ESP_ERROR_CHECK` do nothing: handle run-time
  errors, or they go unseen (an SPI transfer that failed to queue hung the board silently).
- Allocate anything sizeable through an allocator (PSRAM), never as static data: builds with
  12 KB, and 2.5 KB, of static arrays no longer booted.
- `SR_HOT` code goes to IRAM (`SR_HOT_SECTION`), which comes out of the same block byte for
  byte: keep the set to about 5 KB and check `.iram0.text` (`xtensa-esp32s3-elf-size -A` on
  `firmware.elf`) before flashing. 13 KB more crashed the board before USB came up (to
  reflash, hold BOOT and press RST).
- The thread pool's stack is taken in `esp32_start()` straight after the display
  (`main_esp32.cpp`).

## Files

`partitions_16MB.csv` is every board's: an upload writes `resources/` as a pack
(`resources.py`) when it changed and keeps LittleFS's `files`. A write stalls both cores 13 to
83 ms.

## Compiler

- The framework's flags come after `build_flags` and turn eight warnings back from errors;
  `werror.py` makes them errors again in our sources, but for `unused-function`. A `-Werror=`
  in `build_flags` loses.
- `tools/check/codegen.py` (after `pio run`, or `--build`) fails when a pixel loop (`CHECKED`)
  in the timed env gets worse (overhead, instructions, stack accesses or calls). Time such a
  change on the device, then `--update`. `--disasm FUNCTION` prints a function's code and
  loops, a perf build's with `--build --flags` (`board.py` puts the normal build back in
  `.pio`), or an experiment's with `--obj FILE`: compile one outside `.pio`, whose objects pio
  keeps while their sources' content is unchanged, so the next check reads the experiment.
- Prefer plain counted loops in per-pixel code: GCC makes them zero-overhead loops, even with a
  conditional store inside, which a Duff's device, entered in the middle, never gets.
- A new loop in a scanline function can change how GCC compiles its other loops, even one that
  never runs in that build (a pixel format's dead branch): stack accesses cost 1 to 2%. A rare
  path goes in an `SR_NOINLINE` function of its own, with its colours copied to locals;
  check that the other builds' object code is unchanged (`objdump -d`, then `cmp`).
- ESP-IDF's `-fno-builtin-memcpy` can make a struct copy a call: copy fields in hot code.

## Maintainer's setup

The boards are two separate sets: `tools/board.py` flashes only this machine's (the Mac's),
without CI; `tools/ci.py --perf <env>` and `--board <env>` run it, with its arguments, on
debian's through the local CI (`tools/ci/6_hardware.md`). Neither reaches the other's boards.
