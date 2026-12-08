# platforms/esp32

Boards, panels, touch controllers, motion sensors and battery readers are described where
they're set up: each env in `platformio.ini`, each board's block in `src/config.h`, each driver
in `lib/lcd`, `lib/touch`, `lib/imu`, `lib/power` and `lib/lcd_display`. A panel's pins are in
its driver, written for one board's wiring.

## Boards

- `T-Display-S3-AMOLED-touch` is the board every T-Display-S3-AMOLED test and timing was made
  on; `-V1` works; `-V2` is untried.
- `Waveshare-S3-Touch-AMOLED-V1` (SH8601) and `-V2` (CO5300, same driver at a 16-column
  offset) work. Don't pulse the TCA9554 expander's pins as Waveshare's Arduino examples
  do: on V1 it kept the panel dark (as does an X offset of 16). Upload resets the board.
- Their landscape is column windows (`lcd_columns_begin` in `lcd_sh8601.cpp`): the CO5300
  ignores a 1-column window and the SH8601 loses pixels of narrow windows at 80 MHz, both of
  which look like a frame not reaching the panel (its last picture stays). A stale or partial
  picture there is the panel, not the drawing: check with a band of solid colours sent from
  `lcd_display_send`, and something moving beside it to see the board is running.
  Waveshare's examples and notes are in `~/Personal/ESP32-S3-Touch-AMOLED-1.8`, LilyGO's
  T-Display-S3 ones in `~/Personal/T-Display-S3`.
- Ports: `platformio_local.ini` (gitignored) sets each env's `upload_port`/`monitor_port` as
  `hwgrep://SER=<USB serial>`, so `pio run -e <env> -t upload` needs no `--upload-port`.
  Never commit serial numbers. `tools/boards.py` lists each board's machine, port and user.
- Two `pio run`s at once can fail each other (`pioarduino-build.py.esp32s3: No
  such file or directory`): the platform edits and restores a file in the shared framework
  package on every build. Build envs in one `pio run`.

## Measuring performance

`tools/board.py <env> --perf`, on a board on this machine, flashes a perf build, prints one
run's timings, each thread's stack use (`perf: stack`) and the heap (`perf: memory`), and
flashes the normal build back. Add `--flags "-DINCLUDE_MAIN -DINCLUDE_CANVAS -DINCLUDE_OVERVIEW"`
for a heavier Nuklear UI. Compare builds of the same suite:
`--rev <old revision>` builds that, though its perf suite may differ.
One build's timings repeat to a fraction of a percent, but code run from flash (3D prepare,
Nuklear's build) moves by up to 50% (`crates 64 prepare`) when any code change moves where it
lands: before bisecting a slowdown, time both revisions with `--pads 0,688,1376`
(`-DPLACEMENT_PAD`): a change within an entry's spread is placement. Pads never move code
against other code, as a function changing size does (`crates 64 prepare` +18%): pad it back
with never-run `.fill` and time again.

Anything else a build prints goes the same way (`tools/board.py <env>`, with `--app`, `--rev`,
`--flags`, `--grep` and `--seconds`): `-DREPORT_FPS=1` prints any app's
frame rate, `-DREPORT_STACK=1` the loop task's and the worker's stack use, every 2 seconds.
Read for 20 seconds or more (the 3D scene's worker peaked after 14). `--snap shot.png` saves a
frame as a PNG from a build with `-DREPORT_SNAPSHOT=1`, which it adds. A run waits while another
has the board (`--no-wait`: exit 2), so flash only through `board.py`.

## Memory

Every board is banded (`LCD_BAND_ROWS` in `platformio.ini`, which says why), and `malloc`s
up to 4 KB go to internal RAM first, so whatever is left fills up whatever the build: compare
the largest block before the display (`-DREPORT_MEMORY=1`). A whole frame (`LCD_BAND_ROWS=0`
through `--flags`, which override the env's own) nearly fills the T-Display-S3-AMOLED's
internal RAM (257,280 bytes, 13 KB left). The room banding frees doesn't speed scanlines:
neither more hot code in IRAM nor the scene's data in internal RAM did.

- The platform's allocator (`default_allocate`) leaves `INTERNAL_RAM_RESERVE` free for ESP-IDF
  and the drivers; apps use it rather than `malloc`.
- `NDEBUG` (`platformio.ini`) makes `assert` and `ESP_ERROR_CHECK` do nothing: handle an error
  that can happen at run time, or it goes unseen (an SPI transfer that failed to queue hung
  the board silently).
- Allocate anything sizeable through an allocator (PSRAM), never as static data: a perf build
  with 12 KB of static arrays, and one with a scene's 2.5 KB array, no longer booted.
- `SR_HOT` code goes to IRAM (`SR_HOT_SECTION`), which comes out of the same block byte for
  byte: keep the set to about 5 KB and check `.iram0.text` (`xtensa-esp32s3-elf-size -A` on
  `firmware.elf`) before flashing. 13 KB more crashed the board before USB came up (to
  reflash, hold BOOT and press RST).
- The thread pool's stack is taken in `setup()` straight after the display, before anything
  else can take the room (see `main_esp32.cpp`).

## Compiler

- `build_unflags` removes the `-Os` the Arduino framework adds after the build flags.
- The framework's flags come after `build_flags` and turn eight warnings back from errors;
  `werror.py` makes them errors again in our sources, but for `unused-function`. A `-Werror=`
  in `build_flags` loses.
- `tools/check/codegen.py` (after `pio run`; `tools/verify.sh` runs both) fails when a pixel loop
  (`CHECKED` in it) in the timed env gets worse: no longer zero-overhead, or more instructions,
  stack accesses or calls. Time such a change on the device; `--update` records it once it is
  meant.
  Disassemble with the compiler's own toolchain (`toolchain-xtensa-esp-elf`), not an older one
  left in `~/.platformio/packages`.
- Prefer plain counted loops in per-pixel code: GCC makes them zero-overhead loops, even with a
  conditional store inside, which a Duff's device, entered in the middle, never gets. Only the
  bitmap scanlines keep one: unrolled by four, they spilled more and measured slower.
- A new loop in a scanline function can change how GCC compiles its other loops, even where
  the new one never runs in that build (a pixel format's dead branch): extra stack accesses cost
  1 to 2%. A rare path goes in an `SR_NOINLINE` function of its own, with its colours copied to
  locals; check that the other builds' object code is unchanged (`objdump -d`, then `cmp`).
- ESP-IDF compiles with `-fno-builtin-memcpy`, so a struct copy can become a call: copy fields
  one by one in hot code.

## Maintainer's setup

With the local CI: `tools/ci.py --perf <env>` and `--board <env>` run `tools/board.py` on the
boards plugged into debian (the AMOLED touch and the T-Display; `tools/ci/6_hardware.md`),
with its arguments.
