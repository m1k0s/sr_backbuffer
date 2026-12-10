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

- **The meter.** Before anything else, find its current resolution (0.01 A or 0.001 A) and
  whether it totals mAh or mWh. With a total, each reading is the total over the phase divided by
  its time: reset at the start, read at the end. Without one, read the display after the phase
  has settled (15 s) and note the lowest and highest seen; film it with a phone beside the serial
  log if the numbers move. At 0.01 A, differences under 10 mA (the 80 MHz saving may be one)
  need the total, or are reported as below the meter's resolution.
- **Wiring.** Mac (or debian) USB port → meter → the same USB-C cable → the board, through the
  whole session. The data stays connected: the serial log marks the phases, and the USB port
  staying up while dark is part of what is measured.
- **Batteries.** The Waveshare boards (V1, V2) charge their on-board Li-ion from USB-C, which
  adds the charge current to every reading: remove it for the session. As a check, every
  phase's log line gives the AXP2101's battery state (`STATUS1` bit 3, `STATUS2` bits 6:5),
  which must say no battery and no charging. The T-Displays
  have no battery attached. Their charger has nothing to charge, but its LED may flicker: that
  draw is constant and stays in the readings.
- **Boards.** The Mac's three first (T-Display-S3-AMOLED-V1, Waveshare-S3-Touch-AMOLED-V1 and -V2)
  with `tools/board.py`. Then debian's two (T-Display-S3-AMOLED-touch, T-Display-S3) with the meter
  moved there and the same builds through `tools/ci.py --board <env>`. The T-Display-S3 is the
  only LCD; the AMOLED-touch is a revision of the V1 and confirms it.

## The measurement build

An app runs every phase by itself, timed and logged, so a board with one button (the Waveshare
boards) needs no input and every board runs the same sequence. Proposed: a small app,
`apps/power_test`, which draws a full-screen fill and logs `power: phase N <name> begin` and
`end`. Each phase holds 60 s, with the phase number in a corner small enough not to change the
picture's lit area noticeably:

| # | Phase | Panel | Draws |
|---|---|---|---|
| 1 | baseline | black, brightness 255 | once (then presents nothing) |
| 2-7 | white at 0, 16, 64, 128, 192, 255 | white | once |
| 8-9 | grey 50% at 128, 255 | grey | once |
| 10 | redrawn | white at 128 | every frame (the transfers' and the core's cost) |
| 11 | dark | off (`platform_keep_screen_on(false)`, `-DIDLE_SECONDS=10`) | nothing, 120 s |

The sequence then repeats once. Readings that differ by more than the meter's resolution between
the two passes mean something unsteady (charging, temperature): find it before going on.

Drawing with real content is the test app (`tools/board.py <env> --flags -DIDLE_SECONDS=0`,
its default scenes) and the 3D scene (`-DTEST_3D_SCENE=1`, both cores busy), each read for
60 s at the default brightness.

For the before and after of the 80 MHz clock, `IDLE_CPU_MHZ` becomes a build switch
(`#ifndef`): `-DIDLE_CPU_MHZ=240` is the clock before e8b4c84, so phase 11 is read in both
builds on each board.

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
