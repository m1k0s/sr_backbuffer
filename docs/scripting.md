# Scripting an app

A script gives an app input without a hand on it: it presses keys, touches the screen, moves the
mouse, and waits in between. Use one to take a screenshot of a particular moment, to reproduce a
bug the same way every time, or to reach the part of a game that you want to
[profile](profiling.md). The app needs no changes, as the platform sends it the same events that
real input does.

| You want | Use | Where |
|---|---|---|
| Input, and screenshots at any point in it | [`--script FILE`](#on-a-desktop) | macOS, Linux, Windows |
| Input on a real board | [`tools/board.py ENV --input SCRIPT`](#on-a-board) | ESP32-S3 |
| One screenshot or a video, with no input | [`--snap` or `--record`](#without-a-script) | `--snap` anywhere, `--record` on the desktops |

- [Quick start](#quick-start)
- [Commands](#commands)
- [On a desktop](#on-a-desktop)
- [On a board](#on-a-board)
- [Finding positions and checking input](#finding-positions-and-checking-input)
- [Recipes](#recipes)
- [Without a script](#without-a-script)
- [When it doesn't work](#when-it-doesnt-work)

## Quick start

This script starts a run of Ruin Dash, then jumps. Save it as `jump.txt`:

```
# Start a run once the title screen is up.
wait 3000
button1 100

# Jump.
wait 2500
button1 100
wait 200
```

On a Mac, build the app with scripts in it, then run the program inside the bundle:

```bash
platforms/macos/build.sh ruin_dash -DREPORT_SNAPSHOT=1
platforms/macos/build/release/ruin_dash.app/Contents/MacOS/ruin_dash --script jump.txt
```

To see the jump, add the line `snap jump.png` at the end. The app writes that frame as it quits.

On a board, the same file (without `snap`, which only the desktops have) goes to `--input`:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --input @jump.txt
```

## Commands

A script has one command on each line. Blank lines and lines that start with `#` are skipped. A
comment can't follow a command on its line.

These work everywhere, so a file with only these runs on a desktop and on a board:

| Command | What it does |
|---|---|
| `wait MS` | Lets the app run for `MS` milliseconds. |
| `KEY MS` | Holds a key down for `MS` milliseconds, such as `button1 100` or `left 2000`. |
| `touch X Y MS` | Holds a finger at `X`, `Y` for `MS` milliseconds. |
| `drag X0 Y0 X1 Y1 MS` | Moves a finger from the first point to the second in `MS` milliseconds. |

These work only on the desktops:

| Command | What it does |
|---|---|
| `move X Y` | Moves the mouse, with no button down. |
| `click X Y [BUTTON]` | Moves the mouse there and clicks. `BUTTON` is `left` (the default), `middle` or `right`. A second click in the same place within 0.4 seconds is a double click. |
| `press X Y [BUTTON]` | Moves the mouse there and presses the button, without letting go. |
| `release X Y [BUTTON]` | Moves the mouse there and lets go of the button. |
| `drag X0 Y0 X1 Y1 MS BUTTON` | With a button's name at the end, drags with the mouse instead of a finger. |
| `scroll DX DY` | Turns the mouse wheel by a number of lines, such as `scroll 0 -1.5`. |
| `frames N` | Lets the app run for `N` frames. |
| `snap FILE` | Writes the last frame that the app drew to `FILE`, as a PNG. The name is the rest of the line, spaces included. |
| `quit` | Ends the script here and quits the app. The end of the script does the same. |

Commands run one after another, so a script can't hold two keys at once.

**Positions** are pixels of the app's backbuffer, from 0, 0 at the top left. They aren't the
window's points, which can differ on a scaled display.

**Keys** have these names:

| Where | Keys |
|---|---|
| Everywhere | `button1` to `button4`, `space`, `enter`, `escape`, `left`, `right`, `up`, `down` |
| Desktops only | `a` to `z`, `0` to `9`, `f1` to `f12`, `shift`, `control`, `alt`, `tab`, `backspace`, `delete`, `home`, `end`, `pageup`, `pagedown` |

`button1` to `button4` are a board's own buttons. A script can press them on a desktop too, and can
press keys on a board that has no such button. A key sends its key events only: it types no text.

## On a desktop

Scripts are left out of normal builds. Build with `-DREPORT_SNAPSHOT=1`, then start the program
itself with `--script`, as `run.sh` and `run.bat` pass their arguments to the compiler and not to
the app:

| Platform | Program |
|---|---|
| macOS | `platforms/macos/build/release/APP.app/Contents/MacOS/APP` |
| Linux | `platforms/linux/build/release/APP` |
| Windows | `platforms\windows\build\release\APP.exe` |

The test app is called `backbuffer`. `--script -` reads the script from standard input, which saves
making a file:

```bash
printf 'wait 500\nclick 515 400\nwait 250\nsnap selected.png\n' |
  platforms/macos/build/release/pack_viewer.app/Contents/MacOS/pack_viewer --script - --snap-size 1024x720
```

**A script makes the same frames every run.** The app's clock moves on by a 60th of a second with
each frame, however long the frame really took, and the window's real mouse, keys and touches are
ignored. `wait MS` runs as many frames as take that long at 60 a second. An app whose frames depend
on something else, such as the date or the machine's memory, can still differ.

**Give the size when positions or pictures matter.** `--snap-size WxH` fixes the backbuffer's size.
Without it, the size of an app that follows its window depends on the screen, so a click could land
somewhere else on another machine. An app that is always upright takes `536x240` as 240 by 536.

**Let the app draw before a `snap`.** Input doesn't draw anything by itself. After a click or a key,
`wait` for a frame or more, or the picture shows the app as it was before.

**In PowerShell, add `| Out-Host`** after the command. PowerShell doesn't wait for a windowed
program otherwise, so the pictures may not be there yet when the next command runs.

The whole script is read before the app's first frame. If a line is wrong, the app says which and
quits without running any of it.

## On a board

`tools/board.py` builds the app, flashes it, and sends it the script over USB while it prints what
the board says. Then it flashes the normal build back. It adds the build flag by itself. The board
has to be [set up](profiling.md#setting-up) first.

`--input` takes the script itself, or `@` and the name of a file. In the command line, semicolons
can separate the commands instead of new lines:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash \
  --input "wait 3000; button1 100; wait 2500; button1 100"
```

A desktop's script takes no semicolons, so use lines in a file meant for both.

A board differs from a desktop in a few ways:

- **Time is real time.** The script starts at the first line that the board prints, or after 3
  seconds if it prints nothing. Begin with a `wait` of 2 or 3 seconds, for the app to start. Two
  runs don't make exactly the same frames.
- **Hold keys and touches for 50 ms or more.** A shorter press can start and end within one frame,
  and the app might miss it.
- **The end of the script doesn't end the run.** `board.py` goes on reading for 30 seconds in all.
  Change that with `--seconds N`, or stop at a line that the app prints with `--until REGEX`. A
  script longer than that is cut off, so raise `--seconds` for it.
- **Touches work without a touch screen.** The app gets the events all the same.

`board.py` prints a `board.py: input ...` line for each press, move and release, so that you can see
what the board was sent between the lines that it printed.

To try several scripts without flashing each time, leave the build on the board with `--keep`, and
then use `--read`:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --input @jump.txt --seconds 10 --keep
tools/board.py T-Display-S3-AMOLED-touch --read --input "button1 100" --seconds 5
```

`--read` doesn't restart the app: it goes on from where the last run left it.

## Finding positions and checking input

A build with `-DREPORT_INPUT=1` prints every event that the app is given, on a board and on the
desktops. Run one by hand, click or touch where you want the script to, and read the positions:

```
input: mouse move 515 400
input: mouse down left 515 400 clicks 1
input: mouse up left 515 400 clicks 1
```

It also shows whether a script's input arrives. On a board, `--grep` leaves the other lines out:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --input @jump.txt --seconds 12 \
  --flags "-DREPORT_INPUT=1" --grep '^input:'
```

```
board.py: input key button1 down
input: key down button1
board.py: input key button1 up
input: key up button1
```

An event that arrives and does nothing is one that the app doesn't use. Ruin Dash takes a click, a
touch and several keys, but many apps take only some of these.

## Recipes

### Pictures before and after

Use as many `snap` commands as you like in one run:

```
wait 500
snap before.png
click 515 400
wait 250
snap after.png
```

### A screenshot from a board, after some input

`board.py --snap` takes one of the first frames that it can, so it can't wait for a script in the
same run. Run the script first and keep the build, then take the picture of what the board shows:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --input "wait 3000; button1 100" \
  --seconds 5 --keep
tools/board.py T-Display-S3-AMOLED-touch --read --snap running.png
```

The app keeps running between the two, so this suits a screen that stays, such as a menu.

### Recording a trace of one moment

`--trace-after` counts from the same moment as the script, so the two can be lined up. This records
from 5 seconds in, just before the second press:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --trace jump.json --trace-after 5 \
  --input "wait 3000; button1 100; wait 2500; button1 100"
```

[Profiling with probes](profiling.md) says how to read the result.

### Reproducing a bug

Find the positions with `-DREPORT_INPUT=1`, write the steps as a script, and end it with a `snap`.
On a desktop, the script then shows the same thing before and after a fix. If the app uses random
numbers, fix its seed as well, such as with Ruin Dash's `-DRUIN_DASH_SEED=1`.

## Without a script

The same desktop builds (`-DREPORT_SNAPSHOT=1`) can write a frame or a video with no input. Only one
of `--snap`, `--record` and `--script` can be used at a time, and each quits the app when it is
done.

| Option | What it does |
|---|---|
| `--snap FILE` | Writes the first frame to `FILE`, as a PNG. |
| `--snap-frame N` | Makes `--snap` write the `N`th frame instead. |
| `--record FILE` | Writes every frame to `FILE` as raw video, at 60 frames a second of the app's own time. It then prints the `ffmpeg` command that makes a normal video of the file. |
| `--record-seconds N` | Records for `N` seconds. The default is 10. |
| `--snap-size WxH` | Fixes the backbuffer's size, also for a script. |

On a board, `tools/board.py ENV --snap FILE` writes a frame.

## When it doesn't work

| What happens | What to do |
|---|---|
| `--script needs a build with -DREPORT_SNAPSHOT=1` | Build the app again with that flag. `run.sh` without it replaces the build. |
| `script: line N: ...` | That line has a mistake. The message says what was expected. Check for a semicolon, or for a comment after a command. |
| `a touch outside the backbuffer` | The position is off the screen, whose size the message gives. Set the size with `--snap-size`. |
| `no step "..."` from `board.py` | The command is wrong, or is one that only the desktops have. |
| A click does nothing | The app may not use the mouse, or its size is different from the one the position was found at. See [finding positions](#finding-positions-and-checking-input). |
| The first key does nothing on a board | The app was still starting. Make the first `wait` longer. |
| The script stops early on a board | The read ended first. Raise `--seconds`. |
| No picture, on a Mac | An app started with `open` has `/` as its working folder. Start the program directly, or give `snap` a full path. |

On a desktop, look for these messages rather than at the exit status, which is 0 after a mistake in
a script too.

The commands are read by `script_compile_line()` in
[`platform_desktop.c`](../platforms/desktop/platform_desktop.c) and `input_schedule()` in
[`board.py`](../tools/board.py).
