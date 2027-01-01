# platforms/esp32

Boards and their drivers are described where they're set up, in `lib/sr_esp32_board/`: each board
in its `board_*.c`, with the pins and mounting of all but its panel, whose driver is written for one
board's wiring. `platformio.ini` has the envs, and `src/config.h` names each one's board.

## ESP-IDF, not Arduino

- Code here uses ESP-IDF's APIs, never Arduino's (`Arduino.h`, `Serial`, `Wire`, `millis` and
  the rest), so that it builds on plain ESP-IDF: `tools/check/arduino.sh` fails on them.
- I2C devices share one bus through `sr_esp32_board_i2c.h`: an image can't mix I2C drivers.
- `lib/sr_esp32/` (a display on any `esp_lcd` panel, the worker, the allocators, resource packs)
  is for others' ESP-IDF projects too (`TODO_esp32_package.md`), as is `lib/sr_esp32_board/` (our
  boards and their drivers): neither includes `app.h` or `platform.h`, nor defines the probe hooks, and
  `sr_esp32` includes nothing of a board's.
- Every env compiles every board and driver, and links those of the board that `config.h`
  names (`BOARD`): a `-DLCD_SPI_CLOCK_HZ` sets it in each driver that has it. Each board stays in
  a file of its own: ESP-IDF's I2C driver, once linked, checks at start-up for the older one.
  PlatformIO links every driver's object file, so every board's env has the start-up code of ESP-IDF's
  I2C and ADC drivers (2.5 KB). The component is an archive, whose programs don't, and so are the
  libraries in the QEMU env (`lib_archive`), which hangs with the ADC's.

## Boards

- `T-Display-S3-AMOLED-touch` is the timing reference. `T-Display-S3-AMOLED` (no touch)
  builds V1 and V2 alike and works on both, but V2 has no second button (its right one is
  RST); `platformio_local.ini` names the boards `-V1` and `-V2`, extending it.
- `Waveshare-S3-Touch-AMOLED` works on V1 (SH8601) and V2 (CO5300, same driver at a 16-column
  offset), found at start-up; `platformio_local.ini` names each board in an env extending it
  (`-V1`, `-V2`, as `.zed/tasks.json` does). Don't pulse the TCA9554 expander's pins as
  Waveshare's Arduino examples do: on V1 it kept the panel dark (as does an X offset of 16).
  Upload resets the board.
- Their landscape is column windows (`sh8601_columns_begin` in `panel_sh8601.cpp`): the CO5300
  ignores a 1-column window and the SH8601 loses pixels of narrow windows at 80 MHz. A stale or
  partial picture there is the panel, not the drawing: check with a band of solid colours sent
  from `sh8601_send`, and something moving beside it to see the board is running.
  Waveshare's examples and notes are in `~/Personal/ESP32-S3-Touch-AMOLED-1.8`, LilyGO's
  T-Display-S3 ones in `~/Personal/T-Display-S3`.
- Ports: `platformio_local.ini` (gitignored) pins each env to a board as
  `hwgrep://SER=<USB serial>`; never commit serial numbers. `tools/boards.py` lists each board's
  machine, port and user (`--local`: this machine's).
- Idle (`IDLE_SECONDS`), a board prints nothing until pressed: a longer read with no input needs
  `-DIDLE_SECONDS=0`. Never deep or light sleep: both stop the USB port (then only BOOT and
  RST can flash it).
- Two `pio run`s at once can fail each other (`pioarduino-build.py.esp32s3: No such file or
  directory`), or delete each other's `.pio/build`: build envs in one `pio run`, and run one by hand
  through `tools/pio_lock.py`, which waits for `board.py`'s and `codegen.py`'s.

## Running on a board

Performance: `/perf` (`.claude/skills/perf/SKILL.md`), the perf suite, baselines, placement,
probes and frame rates.

`tools/board.py <env>` runs an app on a board (with `--app`, `--rev`, `--flags`,
`--grep`, `--seconds`): `-DREPORT_STACK=1` prints both threads' stack use every 2 seconds (read
20 s or more: the 3D scene's worker peaked after 14). `--snap shot.png` saves a frame as a PNG.
`--input "wait 2000; right 5000; touch 100 80 600"` presses keys and touches the screen
(`docs/scripting.md`): reproduce an input bug with it, and check a fix the same way, before
asking the user to press anything. `-DREPORT_INPUT=1` prints every event the app is given
(`input: ...`, `report_input.h`), on the desktops too. `--trace frames.json` records the probes
of a few seconds' frames as a timeline of both cores (`/perf`).
`--esp-idf examples/esp_lcd_panel` runs an ESP-IDF project instead, built in Docker.
A run waits while another has the board (`--no-wait`: exit 2), so flash only through `board.py`.

`tools/board.py QEMU` runs an app in Espressif's emulator (`tools/qemu.py --install`), in a window
that takes keys and the mouse as a finger; a session adds `--headless`, with `--snap` and `--input`.
It shows what only the ESP32 build gets wrong, not its speed, nor anything of a board's panel, touch
or power.

## Memory

Every board is banded (`SR_ESP32_BAND_ROWS` in `sr_esp32.h` says why). `malloc`s up to 4 KB go
to internal RAM first, so it fills whatever the build: compare the largest block before the
display (`-DREPORT_MEMORY=1`). A whole frame (`--flags -DSR_ESP32_BAND_ROWS=1024`) nearly fills
the T-Display-S3-AMOLED's internal RAM (257,280 bytes, 13 KB left).

- The platform's allocator (`sr_esp32_allocator`) leaves `SR_ESP32_INTERNAL_RESERVE` free for
  ESP-IDF and the drivers; apps use it rather than `malloc`.
- The data cache is 64 KB, not the prebuilt libraries' 32 (`DATA_CACHE_KB` in `main_esp32.cpp`,
  through a linker wrap that `data_cache.py` adds and checks), so the heap has 32 KB less.
- `NDEBUG` (`platformio.ini`) makes `assert` and `ESP_ERROR_CHECK` do nothing: handle run-time
  errors, or they go unseen (an SPI transfer that failed to queue hung the board silently).
- Allocate anything sizeable through an allocator (PSRAM), never as static data: builds with
  12 KB, and 2.5 KB, of static arrays no longer booted.
- `SR_HOT` code goes to IRAM (`SR_HOT_SECTION`), which comes out of the same block byte for
  byte: keep the set to about 5 KB and check `.iram0.text` (`xtensa-esp32s3-elf-size -A` on
  `firmware.elf`) before flashing. 13 KB more crashed the board before USB came up (to
  reflash, hold BOOT and press RST).
- The worker's stack is taken straight after the display's pixels (`sr_esp32_display_use_worker`).

## Files

`partitions_16MB.csv` is every board's: an upload writes `resources/` as a pack
(`resources.py`) when it changed and keeps LittleFS's `files`. `package_resources.py` does it for
the PlatformIO package's users, through the same `resources_image.py`. A write stalls both cores 13
to 83 ms.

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
