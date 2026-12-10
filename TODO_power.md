# Measuring the boards' current

The test plan for the measurements in issue 385 ("Boards: measure their current awake, idle and
dark"), with a Plugable USBC-VAMETER3 USB-C meter in line with each board.

## What it answers

1. Each board's current drawing, idle (nothing changing) and dark (`IDLE_SECONDS`).
2. What the 80 MHz CPU clock while dark saves, against the awake clock (240 MHz).
3. On the AMOLEDs, how the current depends on brightness and on how much of the picture is lit;
   on the T-Display-S3 (LCD), on the backlight's brightness alone.
4. The checks e8b4c84 left open: waking by a press (button and touch) sets the clock back and
   shows the picture, and the boards on debian flash through the CI while dark.

## Set-up

- **The meter.** It shows volts, amps to 0.01 A and watts to 0.01 W, with no running total,
  and it doesn't refresh every second. Read the watts: at 5.2 V a step is about 2 mA, five
  times finer than the amps. Read each phase from 20 s in (the meter lags), noting the lowest
  and highest seen, and the volts once per board. Differences under 0.02 W are reported as
  below the meter's resolution.
- **Wiring.** Mac (or debian) USB port → meter → the same USB-C cable → the board, through the
  whole session. The data stays connected: the serial log marks the phases, and the USB port
  staying up while dark is part of what is measured.
- **Batteries.** The Waveshare boards (V1, V2) charge their on-board Li-ion from USB-C, which
  adds the charge current to every reading: remove it for the session. As a check, every
  phase's log line must end `power external, no battery`. The T-Displays read only a battery's
  voltage and log `unknown`; they have no battery attached. Their charger has nothing to
  charge, but its LED may flicker: that draw is constant and stays in the readings.
- **Boards.** The Mac's three first (T-Display-S3-AMOLED-V1, Waveshare-S3-Touch-AMOLED-V1 and -V2)
  with `tools/board.py`. Then debian's two (T-Display-S3-AMOLED-touch, T-Display-S3) with the meter
  moved there and the same builds through `tools/ci.py --board <env>`. The T-Display-S3 is the
  only LCD; the AMOLED-touch is a revision of the V1 and confirms it.

## The measurement build

An app runs every phase by itself, timed and logged, so a board with one button (the Waveshare
boards) needs no input and every board runs the same sequence: `apps/power_test`. Each phase
is a full-screen fill held for `POWER_TEST_PHASE_SECONDS` (60), its pass, number and name small
in a corner, and logs `power: pass P phase N/10 <name> begin` and `end` with the power source:

```bash
tools/board.py <env> --app power_test --flags -DIDLE_SECONDS=10 --keep --seconds 900
```

| # | Phase | Panel | Draws |
|---|---|---|---|
| 1 | baseline | black, brightness 255 | once (then presents nothing) |
| 2-7 | white at 0, 16, 64, 128, 192, 255 | white | once |
| 8-9 | grey 50% at 128, 255 | grey | once |
| 10 | redrawn | white at 128 | every frame (the transfers' and the core's cost) |
| - | dark | off, 10 s after phase 10 (`power: dark`) | nothing: read for 2 minutes |

A press wakes the board and starts the next pass: run two. Readings that differ by more than the meter's resolution between
the two passes mean something unsteady (charging, temperature): find it before going on.

Drawing with real content is the test app (`tools/board.py <env> --flags -DIDLE_SECONDS=0`,
its default scenes) and the 3D scene (`-DTEST_3D_SCENE=1`, both cores busy), each read for
60 s at the default brightness.

For the before and after of the 80 MHz clock, `-DIDLE_CPU_MHZ=240` keeps the awake clock
while dark (as before e8b4c84): read the dark phase in both builds on each board.

## Functional checks (each board)

- Dark at 80 MHz: `tools/board.py <env> --read` still prints, the USB port stays listed
  (`ls /dev/cu.usbmodem*`), and a flash while dark works (on debian: `tools/ci.py --board`).
- Wake by button 1, and by touch where the board has it: the log says
  `idle: ... pressed, the panel is on`, the picture comes back, and a short `--perf` run
  afterwards times as before (the clock was set back to 240 MHz).

## Results

One table per board in an issue 385 comment: phase, mA (pass 1 and 2), the battery state,
the meter's resolution, and how each figure was read (total or display). Then:

- the 80 MHz saving while dark, in mA and as a share of the dark draw;
- the panel's share at each brightness (white minus black), which sets a default brightness;
- anything to file: a dimmer default, dark UI themes on the AMOLEDs, a lower idle clock.

`power_test` stays in the tree if they're cheap to keep (an app is a
folder and an Xcode target); this file is dropped once the results are on the issue.
