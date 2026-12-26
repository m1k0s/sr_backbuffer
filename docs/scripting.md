# Scripting an app

You can write a script that plays input into an app: it presses keys, touches the screen and moves
the mouse at the times you choose. This is useful for taking a screenshot at a particular moment,
for repeating the exact steps that cause a bug, and for reaching the part of a game that you want
to [profile](profiling.md).

You don't have to change the app. It receives the same events from a script as it does from a real
keyboard, mouse or touch screen.

| What you want to do | What to use | Where it works |
|---|---|---|
| Send input to an app on your computer, and take screenshots along the way | [`--script FILE`](#running-a-script-on-a-desktop) | macOS, Linux, Windows |
| Send input to an app on a board | [`tools/board.py ENV --input SCRIPT`](#running-a-script-on-a-board) | ESP32-S3 |
| Take a screenshot without sending any input | [`--snap FILE`](#screenshots-and-videos-without-a-script) | All platforms |
| Record a video without sending any input | [`--record FILE`](#screenshots-and-videos-without-a-script) | macOS, Linux, Windows |

- [Quick start](#quick-start)
- [Commands](#commands)
- [Running a script on a desktop](#running-a-script-on-a-desktop)
- [Running a script on a board](#running-a-script-on-a-board)
- [Finding positions and checking input](#finding-positions-and-checking-input)
- [Examples](#examples)
- [Screenshots and videos without a script](#screenshots-and-videos-without-a-script)
- [Troubleshooting](#troubleshooting)

## Quick start

This script starts a game of Ruin Dash and then makes the character jump. Save it as `jump.txt`:

```
# Wait for the title screen, then press a button to start the game.
wait 3000
button1 100

# Run for a while, then jump.
wait 2500
button1 100
wait 200
```

To run it on a Mac, build Ruin Dash with scripting turned on. Then start the app from the terminal
and give it the script:

```bash
platforms/macos/build.sh ruin_dash -DREPORT_SNAPSHOT=1
platforms/macos/build/release/ruin_dash.app/Contents/MacOS/ruin_dash --script jump.txt
```

The app quits when it reaches the end of the script. If you would like a picture of the jump, add
the line `snap jump.png` to the end of the file.

You can run the same script on a board. Take the `snap` line out first if you added it, because
boards don't support that command:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --input @jump.txt
```

## Commands

Write one command on each line. Blank lines are ignored, and so are lines that start with `#`, which
you can use for comments. A comment needs a line of its own: you can't add one after a command.

The following commands work on desktops and on boards. If a script uses only these, you can run it
on either.

| Command | What it does |
|---|---|
| `wait MS` | Waits for `MS` milliseconds while the app runs. |
| `KEY MS` | Holds a key down for `MS` milliseconds. For example, `left 2000` holds the left arrow key for two seconds. |
| `touch X Y MS` | Touches the screen at `X`, `Y` and holds for `MS` milliseconds. |
| `drag X0 Y0 X1 Y1 MS` | Drags a finger from the first position to the second. The drag takes `MS` milliseconds. |

The following commands work only on desktops:

| Command | What it does |
|---|---|
| `move X Y` | Moves the mouse to `X`, `Y`. |
| `click X Y [BUTTON]` | Moves the mouse to `X`, `Y` and clicks. `BUTTON` can be `left`, `middle` or `right`, and is `left` if you leave it out. To double-click, click twice in the same place within 0.4 seconds. |
| `press X Y [BUTTON]` | Moves the mouse to `X`, `Y`, then presses a mouse button and keeps it down. |
| `release X Y [BUTTON]` | Moves the mouse to `X`, `Y`, then releases a mouse button. |
| `drag X0 Y0 X1 Y1 MS BUTTON` | Drags with the mouse, holding down `BUTTON`. Without a button, `drag` uses a finger. |
| `click "NAME"`, `move "NAME"`, `drag "NAME" DX DY MS` | Uses a button, a list item or another control by its name, instead of a position. See [Names instead of positions](#names-instead-of-positions). |
| `targets` | Prints the names that you can use, with their positions. |
| `scroll DX DY` | Scrolls the mouse wheel. The distances are in lines and can be fractions, such as `scroll 0 -1.5`. |
| `frames N` | Waits for `N` frames instead of a length of time. |
| `command TEXT` | Gives the app a command of its own, such as `command select body_3 #8`. See [Commands of an app's own](#commands-of-an-apps-own). |
| `snap FILE` | Saves the most recent frame to `FILE` as a PNG. The file name can contain spaces. |
| `quit` | Quits the app. You don't need this at the end of a script, where the app quits anyway. |

Each command finishes before the next one starts, so a script can't hold down two keys at the same
time.

### Commands of an app's own

An app can have commands that only it understands. A line that starts with `command` passes the rest to
the app, and then waits for one frame. At the moment, one app has a command:

| App | Command | What it does |
|---|---|---|
| `pack_viewer` | `command select NAME` | Selects a node by its name, exactly as the hierarchy shows it, such as `command select body_3 #8` or `command select group #3`. If several nodes have the same name, it selects the first one. |

If `pack_viewer` doesn't know the command or the name, it prints a message and quits. An app that
has no commands does nothing with the line.

To add a command to an app of yours, handle `APP_EVENT_COMMAND` in its `app_event` function (see
`platforms/common/app.h`).

### Names instead of positions

A position is only right until something on the screen moves. In an app that supports it, you can give
the name of a control instead. At the moment, that app is `pack_viewer`:

```
click "Orbit"
click "minimize" in "Animation"
click "Scenes" right
drag "Speed" -60 0 200 left
```

| Command | What it does |
|---|---|
| `click "NAME" [in "WINDOW"] [BUTTON]` | Clicks the control. |
| `move "NAME" [in "WINDOW"]` | Moves the mouse to the control, for example before a `scroll`. |
| `drag "NAME" [in "WINDOW"] DX DY MS [BUTTON]` | Drags from the middle of the control, `DX` pixels to the right and `DY` pixels down. As with positions, `drag` uses a finger if you leave out the button. |

A control's name is the text in it, or the label to its left, exactly as the app shows it. The buttons in
the title bar of a window are called `close` and `minimize`. A part of a control has the control's name, a
slash and its own: `bearer/expand` is the arrow that opens `bearer` in a tree. In `pack_viewer`,
`Position X/label` is the label that you drag to change the number, `Sheet/6` is a frame of a sprite sheet,
and `coins/Textures` is `coins` in the list of textures, as other lists have a `coins` too. To see all the names, add the line `targets`
to your script. It prints a line for each control, with its window, its position and size, and its names:

```
Pack: 14 69 87 18 "Orbit"
Inspector: 798 213 202 18 "Visible"
```

The app looks for the name when it reaches the line. If it can't find the name, it prints a message and
quits, so a script never carries on after a click that missed. Keep the following in mind:

- **The control must be on the screen.** If it is in a list that scrolls, scroll to it first.
- **The name must be the only one.** If several controls have the name, add `in "WINDOW"` with the title
  of the window. While a list is open, its items are found before anything under it.
- **After a click, give the app a moment.** Something that the click opens has no name until the app has
  drawn it, so put a `wait` between the two.

To support names in an app of yours, set `find_target` and `list_targets` in its `app_configure` function
(see `platforms/common/app.h`). For an app that uses Nuklear, `nuklear_backbuffer.h` finds the controls.

### Positions

Positions are in pixels of the app's backbuffer, and 0, 0 is the top left corner. On a high-DPI
screen, these can be different from the coordinates that your operating system uses for the window.

### Key names

| Where they work | Names |
|---|---|
| Desktops and boards | `button1` to `button4`, `space`, `enter`, `escape`, `left`, `right`, `up`, `down` |
| Desktops only | `a` to `z`, `0` to `9`, `f1` to `f12`, `shift`, `control`, `alt`, `tab`, `backspace`, `delete`, `home`, `end`, `pageup`, `pagedown` |

The names `button1` to `button4` stand for the physical buttons on a board. You can use any of the
names in the first row on any board or desktop, even if it doesn't have that button or key.

A script can press keys, but it can't type text. Pressing `a` sends the app a key event and doesn't
enter the letter "a" into a text field.

## Running a script on a desktop

Normal builds don't include scripting, so build the app with `-DREPORT_SNAPSHOT=1`:

```bash
platforms/macos/build.sh ruin_dash -DREPORT_SNAPSHOT=1
```

Then start the program that the build made, and pass it `--script`. You can't use `run.sh` or
`run.bat` for this, because they pass their options to the compiler and not to the app. The program
is in one of these places, where `APP` is the app's name:

| Platform | Program |
|---|---|
| macOS | `platforms/macos/build/release/APP.app/Contents/MacOS/APP` |
| Linux | `platforms/linux/build/release/APP` |
| Windows | `platforms\windows\build\release\APP.exe` |

The test app in `apps/demo` is an exception: its program is called `backbuffer`.

For a short script, you may not want to make a file. Use `--script -` to read the script from
standard input instead:

```bash
printf 'wait 500\nclick 515 400\nwait 250\nsnap selected.png\n' |
  platforms/macos/build/release/pack_viewer.app/Contents/MacOS/pack_viewer \
  --script - --snap-size 1024x720
```

The app reads the whole script before it starts. If there is a mistake in the script, the app prints
the number of the line and quits without running any of the commands.

### Getting the same result every time

A script on a desktop draws the same frames each time you run it. While the script is running, the
app's clock moves forward by exactly 1/60 of a second for each frame, even if the frame took longer
to draw. The app also ignores your real mouse and keyboard, so you can keep using your computer.

There are two things to watch for:

- **The size of the window.** Some apps change their size to suit the screen, so a position that is
  right on one computer can be wrong on another. Add `--snap-size WxH` to choose the size yourself,
  for example `--snap-size 1024x720`. If an app only works in portrait, the width and height are
  swapped when they need to be.
- **Anything else that changes between runs.** An app that shows the date or the amount of free
  memory, for example, will still look different each time.

### Taking screenshots

The `snap` command saves the last frame that the app drew. When you send some input, the app needs
time to draw the result, so put a `wait` between the input and the `snap`. Otherwise, the
screenshot shows the app as it was before the input.

If you use PowerShell on Windows, add `| Out-Host` to the end of the command that starts the app.
Without it, PowerShell carries on before the app has finished, and the screenshots may not have been
saved yet.

## Running a script on a board

Use `tools/board.py` to run a script on a board. It builds the app with scripting turned on, flashes
it to the board, and sends the script over USB. While the script runs, it shows you what the board
prints. When it has finished, it flashes the normal build of the test app back to the board.

If you haven't used `tools/board.py` before, [set up your board](profiling.md#setting-up) first.

You can write the script directly in the command. Use semicolons to separate the commands:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash \
  --input "wait 3000; button1 100; wait 2500; button1 100"
```

To use a script from a file, put `@` before the name of the file:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --input @jump.txt
```

Semicolons work only with `tools/board.py`. If you also want to run a file on a desktop, put each
command on its own line.

### Timing on a board

A board runs a script in real time, so two runs won't draw exactly the same frames. Keep the
following in mind when you write a script for a board:

- **Give the app time to start.** The script begins when the board prints its first line of output,
  or after 3 seconds if the board hasn't printed anything. The app may still be loading at that
  point, so start your script with a `wait` of 2 or 3 seconds.
- **Hold each key or touch for at least 50 milliseconds.** If a press is too short, it can begin and
  end during a single frame, and some apps won't notice it.
- **Allow enough time for a long script.** `tools/board.py` stops after 30 seconds, even if the
  script hasn't finished. Use `--seconds` to give it longer.

`tools/board.py` also keeps reading after the script has finished, until its 30 seconds are over. To
stop sooner, use a smaller number of `--seconds`. You can also use `--until REGEX` to stop when the
board prints a line that matches a regular expression.

You can send touches to any board, including one without a touch screen.

### Running several scripts

Flashing the board takes a while. If you want to try several scripts, add `--keep` to the first
command so that your app stays on the board. You can then use `--read` to send more input without
flashing again:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --input @jump.txt --seconds 10 --keep
tools/board.py T-Display-S3-AMOLED-touch --read --input "button1 100" --seconds 5
```

The app doesn't restart between these commands. The second script carries on from wherever the first
one left the app.

## Finding positions and checking input

If you build an app with `-DREPORT_INPUT=1`, it prints every input event that it receives. This
helps you find the positions to use in a script. Run the app, click or touch the places you are
interested in, and copy the positions from the output:

```
input: mouse move 515 400
input: mouse down left 515 400 clicks 1
input: mouse up left 515 400 clicks 1
```

You can also use it to check that the input from a script reaches the app. This command runs a
script on a board, and uses `--grep` to show only the lines about input:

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

The lines that start with `board.py:` show what was sent to the board. The lines that start with
`input:` show what the app received.

If the app receives an event but nothing happens, the app probably doesn't use that kind of input.
For example, an app that was written for touch may ignore the mouse.

## Examples

### Taking screenshots before and after a click

A script can take as many screenshots as you like:

```
wait 500
snap before.png
click 515 400
wait 250
snap after.png
```

### Taking a screenshot on a board

Boards don't support the `snap` command, but `tools/board.py` has a `--snap` option. It takes the
screenshot as soon as it can and doesn't wait for a script, so you need two commands. The first one
runs the script and leaves the app on the board. The second one takes the screenshot:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --input "wait 3000; button1 100" \
  --seconds 5 --keep
tools/board.py T-Display-S3-AMOLED-touch --read --snap running.png
```

The app keeps running between the two commands, so you can't choose the exact frame. This works best
for something that stays on the screen, such as a menu.

### Profiling a particular moment

You can use a script and [record a trace](profiling.md) at the same time, on a board or a desktop.
The `--trace-after` option sets when the recording starts. It is measured from the same moment as
the start of the script, so you can work out the right time from your `wait` commands.

In this example, the recording starts after 5 seconds, just before the character jumps:

```bash
tools/board.py T-Display-S3-AMOLED-touch --app ruin_dash --trace jump.json --trace-after 5 \
  --input "wait 3000; button1 100; wait 2500; button1 100"
```

On a desktop, build the app with `--trace`, which turns scripting on as well. Then start it with
both options. Here, `jump.txt` is the script from the [quick start](#quick-start):

```bash
platforms/macos/build.sh ruin_dash --trace
platforms/macos/build/release/ruin_dash.app/Contents/MacOS/ruin_dash --script jump.txt \
  --trace jump.json --trace-after 5
```

### Reproducing a bug

1. Build the app with `-DREPORT_INPUT=1`, and use it to find the positions you need.
2. Write a script that repeats the steps that cause the bug, and add a `snap` at the end.
3. Run the script before and after you fix the bug, and compare the two screenshots.

If the app uses random numbers, make sure that it uses the same ones each time. Ruin Dash, for
example, has a build flag for this: `-DRUIN_DASH_SEED=1`.

## Screenshots and videos without a script

If you don't need to send any input, you can take a screenshot or record a video without writing a
script. On a desktop, build the app with `-DREPORT_SNAPSHOT=1` and start it with one of these
options:

| Option | What it does |
|---|---|
| `--snap FILE` | Saves the first frame to `FILE` as a PNG, then quits. |
| `--snap-frame N` | Used with `--snap` to save frame number `N` instead of the first one. |
| `--record FILE` | Records a video to `FILE`, then quits. The video isn't compressed, so the app prints an `ffmpeg` command that you can use to convert it. |
| `--record-seconds N` | Used with `--record` to set the length of the video. The default is 10 seconds. |
| `--snap-size WxH` | Sets the size of the picture or the video. You can also use this with `--script`. |

You can use only one of `--snap`, `--record` and `--script` at a time.

To take a screenshot of an app on a board, use `tools/board.py ENV --app APP --snap FILE`.

## Troubleshooting

### On a desktop

| Problem | What to do |
|---|---|
| The app prints `--script needs a build with -DREPORT_SNAPSHOT=1`. | Build the app again with that flag. If you have used `run.sh` or `build.sh` without the flag since then, it will have replaced your build. |
| The app prints `script: line N: ...`. | There is a mistake on that line, and the rest of the message explains what the app expected. Two common causes are a semicolon between commands and a comment after a command. |
| The app prints `a touch outside the backbuffer`. | The position is outside the screen. The message includes the size of the screen, which you can change with `--snap-size`. |
| The app prints `no widget in view is called ...`. | Check the name against the output of `targets`. If the control appears after a click, add a `wait` before this line. |
| A click has no effect. | The app may not use the mouse, or it may be running at a different size from the one you used to find the position. See [Finding positions and checking input](#finding-positions-and-checking-input). |
| The screenshot is missing on a Mac. | If you started the app with `open`, it doesn't run in your current folder. Start the program directly, or use a full path for the screenshot. |

If you run the app from a shell script or a test, check its output for these messages. You can't
rely on the exit status, because it is 0 even when there is a mistake in the script.

### On a board

| Problem | What to do |
|---|---|
| `board.py` prints `no step "..."`. | Check the spelling of the command, and check that it is one that [works on boards](#commands). |
| The first key press has no effect. | The app was probably still starting. Use a longer `wait` at the beginning of the script. |
| The script stops before the end. | `board.py` ran out of time. Use `--seconds` to give it longer. |
