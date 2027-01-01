#!/usr/bin/env python3
# Flashes an ESP32 board with a build of an app (the test app by default), reads what it prints
# on its USB serial port, and flashes the normal build back: on the Mac's boards by hand, and on
# debian's through the local CI (tools/ci.py --board, .github/workflows/board.yml).
#
#   tools/board.py ENV --perf [--flags FLAGS]    one run of the perf suite (apps/demo/tests_perf.c)
#   tools/board.py ENV --perf --pads 0,688,1376 [--rev REV]   a run at each code placement
#   tools/board.py ENV --perf --against master [--pads 0,688,1376] [--flags -DPERF_ONLY=arc]
#   tools/board.py ENV --perf --against-lib v1.2   today's perf suite on REV's libraries
#   tools/board.py ENV --perf --against master --pad-function-against sr_fill_arc=96
#   tools/board.py ENV --perf --pad-function sr_fill_arc=0,32,64   a run at each size of pad
#   tools/board.py ENV --flags "-DREPORT_STACK=1 -DTEST_3D_SCENE=1" --grep '^stack:' --seconds 20
#   tools/board.py ENV --read --seconds 10       the board as it is, without flashing
#   tools/board.py ENV --fps --app animation_viewer [--against master] [--pads 0,688,1376]   an app's frames
#   tools/board.py ENV --fps --step 33 --app ruin_dash --against master   the same frames in each build
#   tools/board.py ENV --snap shot.png --flags -DTEST_3D_SCENE=1   a frame of a build, as a PNG
#   tools/board.py ENV --trace frames.json --app scene_raid   where each frame's time goes, on a timeline
#   tools/board.py ENV --flags "-DTEST_3D_SCENE=1 -DREPORT_FPS=1" --input "wait 3000; right 5000; left 300"
#   tools/board.py ENV --esp-idf examples/esp_lcd_panel   an ESP-IDF project, such as the component's examples
#   tools/board.py QEMU --app ruin_dash          in an emulator's window, which takes keys and the mouse
#
# --flags are the build's extra flags (PLATFORMIO_BUILD_FLAGS), which replace (-D) or remove (-U)
# the env's own definitions of the macros they name (platforms/esp32/flags.py), --app the app in
# apps/ (SR_APP), and --rev a revision to build instead of the working tree (from git archive,
# in a temporary folder; fetched first if this clone doesn't have it, as on the local CI's shallow checkout,
# which needs a branch, a tag or a full SHA). The output is the lines from the last one matching
# --from (or from the start) to the first matching --until (or for --seconds, 30 by default), of
# them those matching --grep, between "board.py: begin" and "board.py: end" lines, each printed
# as it comes (with --from or --pads, all at the end); a panic's lines are always printed, at
# the end. --perf builds with -DTEST_PERF=1 and reads from "perf: begin" to
# "perf: end", for 600 s at most. --pads builds the perf suite with each -DPLACEMENT_PAD=N
# (sr_esp32_board.c), which moves the code in flash, and gives a line an entry: its median (and
# its record and replay parts'), range, spread and the time at each placement; other lines are
# the first run's, then any of a later run's that differ, marked with its pad. A change that moves an entry by less than its spread
# is placement, not the change: compare a branch and --rev master this way. Exit status 1 if --until didn't come in time, the board
# panicked, or a build failed. The normal build goes back after a build with flags, an app or a
# revision, however the read ended, unless --keep: the test app, from the working tree. Every build
# turns its panel off after IDLE_SECONDS without input (main_esp32.cpp) and then prints nothing,
# except the perf suite's, which keeps it on: a longer read needs --flags -DIDLE_SECONDS=0. Progress
# goes to stderr, with what the read missed: nothing from the board, no line matching --from or
# --grep, or a last line with no newline (which --grep never sees). PlatformIO's output shows only
# when a build or upload fails (its last 40 lines), or all of it as it comes with -v.
# Two failures that need a hand on the board say so and stop, without retrying: an upload that
# can't reach the board's download mode, and a flash followed by nothing for the whole read when
# --until, --from, --grep, --snap or --trace expected lines.
#
# --against REV times REV's build first, then the working tree's (or --rev's), each at every pad
# when --pads is given, and prints each entry once: REV's time, the other's and the change in %,
# then the same two times of its record and replay parts on a banded display (with --pads, the
# medians and each side's spread), an entry only one side times marked so;
# the other lines are the second build's. --against-lib REV does the same with the working tree
# whose lib/ (the libraries alone) is REV's, so that today's perf suite, with entries REV's lacks,
# times the old library. Both need --perf or --fps.
#
# --fps times the frames of any app, on its own or with --against, --against-lib, --pads,
# --pad-function and --input as --perf does. It builds with -DREPORT_FPS=1 and with vsync off
# (-DVSYNC_FPS=0), which would hold an app at 30 frames a second, and reads the frame rate every 2
# seconds for --seconds (30). The app is one entry, "perf: APP frame": the time a frame took,
# averaged over those reports but the first, which counts the start-up, with every run cut to as
# many as the shortest has. The frame rates of each run follow, to see where in it two builds
# differ. The app must do the same in each run: play itself, or be played by --input. A revision
# from before VSYNC_FPS could be 0 has its vsync turned off too (without_vsync).
#
# --step MS moves the app's clock on MS milliseconds with each frame (-DCLOCK_STEP_MS), whatever
# time the frame took, for an app that plays itself. By the board's clock, a build draws as many
# frames of each part of the app as it has time for: more of a still one, whose bands are skipped
# at hundreds a second, so the average depends on where those fall, and each report covers other
# frames in each build. With a step every build draws the same frames, a report comes every 2
# seconds of the app's clock and says which frame it ends with, and only the reports that every run
# has are compared. --seconds is still how long the board is read. Not with --input, whose waits
# are the host's seconds, nor for a revision from before CLOCK_STEP_MS.
#
# --pad-function NAME=BYTES adds never-run bytes to the end of a function (tools/pad_function.py),
# and --pad-function-against to REV's: code after a function that changed size moves against the
# code before it, which --pads doesn't show, as it moves both. With the smaller side's function
# padded to the size of the other's, what still differs isn't that. NAME is as in the source, or
# with GCC's suffix (.constprop.0) when it has several copies. tools/check/codegen.py --sizes REV
# prints the sizes, and these arguments; with --match-addresses, those that start every function
# at the same address in both builds. A pad that reaches no function fails the run. With --perf,
# NAME=N,N,... is a run at each size, 0 among them for none, summed up as --pads does: an entry
# that moves with the pad by as much as a slowdown did is placement. Functions with several sizes
# step through them together, one with a single size keeps it in every run, and with --against each
# build runs its own.
#
# --snap FILE asks the board for a frame ("snap" on its serial port, every few seconds until it
# begins one; see snapshot in main_esp32.cpp) and writes it to FILE as a PNG, ending the read
# (exit status 1 if none came in time, or each failed its crc). It flashes a build with
# -DREPORT_SNAPSHOT=1 (and any --flags, --app or --rev) and snaps one of its first frames; with
# --read, the board as it is, which must be running such a build (one left there by --keep).
#
# --trace FILE records the probes (SR_PROBE_BEGIN) of the frames from --trace-after seconds (2)
# after the board's first line on, and what the default allocator allocates and frees, and writes
# them to FILE as a timeline of both cores: Chrome's trace format, which https://ui.perfetto.dev
# opens (the file stays in the browser) and Tracy's tracy-import-chrome converts for its viewer.
# It ends the read, with exit status 1 if none came in time. The board records until TRACE_EVENTS
# (8192 for each core, two a run of a probe and one a block allocated or freed) or 10 seconds, and
# sends the whole frames afterwards (trace in main_esp32.cpp). It flashes a build with
# -DREPORT_TRACE=1 -DSR_PROBE_HOOKS=1 -DREPORT_SNAPSHOT=1, or with --read asks the board as it is.
# With --input, the script starts at the same first line: --trace-after says how far into it.
#
# --input SCRIPT presses the board's keys and touches its screen, through the same build's
# commands (command_key and command_touch in main_esp32.cpp), so that a session can reproduce
# what a hand on the board does. SCRIPT is the steps themselves, or @FILE for a file of them
# (docs/scripting.md). They are separated by semicolons or line ends, and blank lines and those
# that start with # are skipped, so that a file with only these steps, one a line, is also a
# script for the desktops' --script. They start once the board prints its first line or 3 s into
# the read, whichever is first (an app may print nothing), so begin with "wait 2000" or so for
# the app to start:
# "wait MS"; "KEY MS", KEY held for MS milliseconds (button1 to button4,
# space, enter, escape, left, right, up, down); "touch X Y MS", a finger held at X, Y in
# backbuffer pixels; "drag X0 Y0 X1 Y1 MS", a finger moved from one to the other. Each command
# sent is an output line, "board.py: input ...", among the board's, whatever --grep. The read
# goes on after the script, for --seconds or to --until.
#
# --esp-idf FOLDER flashes the working tree's ESP-IDF project in FOLDER, rather than an app, built for
# the ESP32-S3 in the Docker image that tools/check/esp_idf.sh names (DOCKER_HOST=ssh://HOST for
# another machine's Docker). Its --flags are settings of menuconfig's, such as
# "CONFIG_SR_PIXEL_RGB565=y". It takes the options that read lines (--seconds, --grep, --until), not
# those that need the platform's code, such as --perf, --snap and --input.
#
# The QEMU env runs in Espressif's emulator of the ESP32-S3 (tools/qemu.py, which installs it and has
# the keys and the mouse), in a window, until the window is closed, q is typed here or the run ends
# as another would (--seconds, --until, --snap). --headless goes without the window, for 30 seconds. It
# takes the options that build and read, but those that time: it runs at the computer's speed. Its flash
# is a file in .pio (qemu_upload.py), so the app's files last, and no other build goes back on it.
#
# The board is ENV's ports in platformio_local.ini (hwgrep://SER=<serial>: by serial number, as
# the ports swap); an env without them is refused, as PlatformIO would guess another board's
# port, and one whose port matches no USB device is refused before building. The port is opened
# as pyserial opens it by default, DTR and RTS raised, which leaves a running board alone. Needs
# pyserial: without it, runs itself again with PlatformIO's Python.
#
# One run has a board at a time, whatever checkout it runs from: from before it first flashes or
# reads until the normal build is back, it holds an flock on a file named for the board's port in
# /tmp/sr_backbuffer_boards/, where it writes its pid, checkout, arguments and start time. Another
# run waits for the board, saying who has it, or with --no-wait exits with status 2. The lock goes
# when its process ends, however it ends.
import argparse, base64, collections, configparser, json, math, os, re, shlex, shutil, struct, subprocess, sys, tarfile, tempfile, time, zlib

# Each line as it comes, into a pipe or a file too, for whoever follows the output.
sys.stdout.reconfigure(line_buffering=True)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pad_function, pio_lock, qemu, revision
try:
    import fcntl
except ImportError:
    fcntl = None   # Windows: no lock

try:
    import serial
except ImportError:
    pio_python = os.path.expanduser('~/.platformio/penv/bin/python')
    if '--check-args' in sys.argv:
        serial = None
    elif os.path.exists(pio_python) and sys.executable != pio_python:
        os.execv(pio_python, [pio_python] + sys.argv)
    else:
        sys.exit('board.py: needs pyserial (PlatformIO\'s Python has it)')

# What ESP-IDF prints when the board panics or a task overflows its stack.
panic = re.compile(r'Guru Meditation|Backtrace:|abort\(\) was called|stack overflow|Stack canary')
open_seconds = 15   # for the port to come back after a flash resets the board


def progress(text):
    print(f'board.py: {text}', file=sys.stderr, flush=True)


def glued(argv):
    # argparse takes a lone value starting with '-' ("-DTEST_PERF=1") for an option.
    out = []
    i = 0
    while i < len(argv):
        if argv[i] in ('--flags', '--from', '--until', '--grep', '--rev', '--against', '--against-lib') and i + 1 < len(argv):
            out.append(f'{argv[i]}={argv[i + 1]}')
            i += 2
        else:
            out.append(argv[i])
            i += 1
    return out


def head_args():
    # tools/ci.py's arguments, from the pushed commit's Board-Args trailer.
    text = subprocess.run(['git', '-C', repo, 'log', '-1', '--format=%(trailers:key=Board-Args,valueonly,separator= )'],
                          check=True, capture_output=True, text=True).stdout.strip()
    return shlex.split(text) if text else ['--perf']


parser = argparse.ArgumentParser(allow_abbrev=False)
parser.add_argument('env')
parser.add_argument('--flags', default='', help='extra build flags, e.g. "-DREPORT_STACK=1 -DTEST_3D_SCENE=1"')
parser.add_argument('--app', help='the app in apps/ to build (SR_APP; the test app by default)')
parser.add_argument('--esp-idf', metavar='FOLDER', help='flash the ESP-IDF project in this folder, such as '
                    'examples/esp_lcd_panel, not an app: --flags are then settings of menuconfig\'s')
parser.add_argument('--rev', help='build this git revision instead of the working tree')
parser.add_argument('--against', metavar='REV', help='with --perf or --fps, time REV\'s build too and print each '
                    'entry\'s change from it')
parser.add_argument('--against-lib', metavar='REV', help='as --against, with REV\'s lib/ in the working tree: today\'s '
                    'perf suite on the old libraries')
parser.add_argument('--perf', action='store_true', help='the perf suite: -DTEST_PERF=1, from "perf: begin" to "perf: end"')
parser.add_argument('--fps', action='store_true', help='time the app\'s frames, with vsync off: their average, and the '
                    'frame rate every 2 seconds')
parser.add_argument('--step', metavar='MS', type=int, help='with --fps, move the app\'s clock on this many milliseconds '
                    'a frame (33 is 30 frames a second), so that every build draws the same frames: for an app that '
                    'plays itself')
parser.add_argument('--pads', metavar='N,N,...', help='with --perf or --fps, a run at each PLACEMENT_PAD, e.g. 0,688,1376: '
                    'each entry\'s median, range and every run\'s time')
parser.add_argument('--pad-function', metavar='NAME=N[,N...]', action='append', default=[], help='add N never-run bytes '
                    'to the end of this function (repeatable); with --perf or --fps, several are a run at each')
parser.add_argument('--pad-function-against', metavar='NAME=N[,N...]', action='append', default=[], help='the same in the '
                    'build of --against or --against-lib')
parser.add_argument('--read', action='store_true', help="don't flash: read the board as it is")
parser.add_argument('--keep', action='store_true', help="leave the build on the board")
parser.add_argument('--no-wait', action='store_true', help='if another run has the board, exit with status 2 rather '
                    'than wait for it')
parser.add_argument('--from', dest='start', metavar='REGEX', help='output from the last line matching this')
parser.add_argument('--until', metavar='REGEX', help='stop after a line matching this')
parser.add_argument('--grep', metavar='REGEX', help='output only the lines matching this')
parser.add_argument('--seconds', type=float, help='read for at most this long (30; 600 with --perf)')
parser.add_argument('--output', metavar='FILE', help='write the output to FILE too')
parser.add_argument('--snap', metavar='FILE', help='write the next frame the board shows to FILE, a PNG')
parser.add_argument('--trace', metavar='FILE', help='record the probes and allocations of some frames and '
                    "write them to FILE, Chrome's trace format (Perfetto opens it)")
parser.add_argument('--trace-after', metavar='SECONDS', type=float, default=2, help="when to start --trace's recording, "
                    "after the board's first line (2)")
parser.add_argument('--input', metavar='SCRIPT', help='press keys and touch the screen once the board starts, e.g. '
                    '"wait 2000; right 5000; touch 100 120 800", or @FILE to read the steps from FILE (docs/scripting.md)')
parser.add_argument('--headless', action='store_true', help='with QEMU, no window: reads for 30 seconds, as from a board')
parser.add_argument('-v', '--verbose', action='store_true', help="PlatformIO's output as it builds and flashes, on stderr")
parser.add_argument('--args-from-head', action='store_true', help="add the HEAD commit's Board-Args trailer (tools/ci.py)")
parser.add_argument('--check-args', action='store_true', help='check the arguments and exit, without pyserial (tools/ci.py)')
repo = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
argv = glued(sys.argv[1:])
args = parser.parse_args(argv)
if args.args_from_head:
    args = parser.parse_args(argv + glued(head_args()))
if args.perf:
    args.flags = f'-DTEST_PERF=1 {args.flags}'.strip()
    args.start = args.start or 'perf: begin'
    args.until = args.until or 'perf: end'
emulated = args.env == 'QEMU'
seconds = args.seconds or (600 if args.perf else math.inf if emulated and not args.headless else 30)
if args.fps:
    if args.perf or args.snap or args.trace or args.start or args.until or args.grep:
        parser.error('--fps goes without --perf, --snap, --trace, --from, --until and --grep')
    if args.step is not None and args.input:
        parser.error('--step goes without --input, whose waits are the host\'s seconds, not the app\'s')
    if args.step is not None and not 1 <= args.step <= 1000:
        parser.error('--step goes from 1 to 1000 milliseconds')
    # A flag of --flags' own replaces one of these. An app may have an IDLE_SECONDS of its own.
    given = {'REPORT_FPS': 1, 'VSYNC_FPS': 0, **({'IDLE_SECONDS': 0} if seconds > 240 else {}),
             **({'CLOCK_STEP_MS': args.step} if args.step is not None else {})}
    args.flags = ' '.join([f'-D{name}={value}' for name, value in given.items() if f'-D{name}' not in args.flags]
                          + [args.flags]).strip()
    args.grep = '^fps:'
elif args.step is not None:
    parser.error('--step goes with --fps')
timing = args.perf or args.fps
if emulated and (timing or args.trace or args.esp_idf or args.read or args.keep):
    parser.error('QEMU goes without --perf, --fps and --trace, as it runs at the computer\'s speed, and without '
                 '--esp-idf, --read and --keep, which are for a board')
if args.headless and not emulated:
    parser.error('--headless goes with QEMU')
if args.read and (args.flags or args.app or args.rev):
    parser.error('--read flashes nothing, so takes no --flags, --perf, --fps, --app or --rev')
if args.esp_idf and (args.app or args.rev or args.read or timing or args.snap or args.trace or args.input or args.pad_function):
    parser.error('--esp-idf goes with --flags, --keep and the options that read lines: the others need an app of ours')
if args.esp_idf and not os.path.isfile(os.path.join(repo, args.esp_idf, 'CMakeLists.txt')):
    parser.error(f'--esp-idf: no ESP-IDF project in {args.esp_idf}')
against = args.against or args.against_lib
if against and (not timing or args.snap or args.read):
    parser.error('--against and --against-lib go with --perf or --fps, without --snap or --read')
if args.trace and (args.snap or args.perf):
    parser.error('--trace goes without --snap and --perf')
if args.against and args.against_lib:
    parser.error('--against or --against-lib, not both')
pads = []
if args.pads:
    if not timing or args.snap:
        parser.error('--pads goes with --perf or --fps, without --snap')
    if 'PLACEMENT_PAD' in args.flags:
        parser.error('--pads sets PLACEMENT_PAD: not in --flags too')
    try:
        pads = [int(pad) for pad in args.pads.split(',')]
    except ValueError:
        parser.error(f'--pads takes byte counts separated by commas, not {args.pads}')
    if any(pad < 0 or pad % 4 for pad in pads) or len(set(pads)) != len(pads):
        parser.error('--pads are distinct multiples of 4 (sr_esp32_board.c)')
if args.pad_function_against and not against:
    parser.error('--pad-function-against goes with --against or --against-lib')
if args.pad_function and args.read:
    parser.error('--read flashes nothing, so takes no --pad-function')
if (args.pad_function or args.pad_function_against) and os.name == 'nt':
    parser.error('--pad-function needs macOS or Linux')


def function_pad_steps(given):
    # A build's --pad-function arguments as its runs: [(label, [NAME=BYTES, ...])], one run when each
    # has a single size, none when there are no arguments.
    sizes = {}
    for pad in given:
        match = re.fullmatch(r'([\w$.]+)=(\d+(?:,\d+)*)', pad)
        counts = [int(count) for count in match.group(2).split(',')] if match else []
        if not counts or any(count % 4 for count in counts) or counts == [0] or len(set(counts)) != len(counts):
            parser.error(f'a function\'s pad is NAME=N or NAME=N,N,..., distinct multiples of 4, not {pad}')
        if match.group(1) in sizes:
            parser.error(f'{match.group(1)} is padded twice in one build')
        sizes[match.group(1)] = counts
    stepped = [counts for counts in sizes.values() if len(counts) > 1]
    if len({len(counts) for counts in stepped}) > 1:
        parser.error('functions padded by several sizes step together: give each as many')
    if stepped and (not timing or args.snap or pads):
        parser.error('several sizes of a function\'s pad go with --perf or --fps, without --snap or --pads')
    steps = []
    for step in range(len(stepped[0]) if stepped else 1 if sizes else 0):
        each = {name: counts[step] if len(counts) > 1 else counts[0] for name, counts in sizes.items()}
        steps.append(('+'.join(str(counts[step]) for counts in stepped), [f'{name}={n}' for name, n in each.items() if n]))
    return steps


function_pads, function_pads_against = (function_pad_steps(given) for given in (args.pad_function, args.pad_function_against))
stepped = max(len(function_pads), len(function_pads_against)) > 1


def input_schedule(script):
    # The commands of an --input script, or of the file that @FILE names, as (seconds from its
    # start, command), in order.
    if script.startswith('@'):
        try:
            # utf-8-sig: Windows' editors may start a file with a byte order mark.
            with open(script[1:], encoding='utf-8-sig') as file:
                script = file.read()
        except (OSError, UnicodeDecodeError) as error:
            parser.error(f"--input: can't read {script[1:]}: {error}")
    lines = [line for line in script.splitlines() if not line.lstrip().startswith('#')]
    keys = ('button1', 'button2', 'button3', 'button4', 'space', 'enter', 'escape', 'left', 'right', 'up', 'down')
    at, schedule = 0.0, []
    for step in filter(None, (step.strip() for line in lines for step in line.split(';'))):
        words = step.split()
        try:
            numbers = [int(word) for word in words[1:]]
        except ValueError:
            numbers = None
        counts = {'wait': 1, 'touch': 3, 'drag': 5}
        if numbers is None or len(numbers) != counts.get(words[0], 1) or words[0] not in list(counts) + list(keys) \
                or numbers[-1] < 0:
            parser.error(f'--input: no step "{step}": wait MS, KEY MS (KEY one of {", ".join(keys)}), '
                         'touch X Y MS or drag X0 Y0 X1 Y1 MS')
        seconds = numbers[-1] / 1000
        if words[0] in keys:
            schedule += [(at, f'key {words[0]} down'), (at + seconds, f'key {words[0]} up')]
        elif words[0] == 'touch':
            schedule += [(at, f'touch down {numbers[0]} {numbers[1]}'), (at + seconds, 'touch up')]
        elif words[0] == 'drag':
            x0, y0, x1, y1 = numbers[:4]
            moves = max(1, round(seconds / 0.05))
            schedule.append((at, f'touch down {x0} {y0}'))
            schedule += [(at + seconds * i / moves, f'touch move {x0 + (x1 - x0) * i // moves} {y0 + (y1 - y0) * i // moves}')
                         for i in range(1, moves + 1)]
            schedule.append((at + seconds, 'touch up'))
        at += seconds
    return schedule


inputs = input_schedule(args.input) if args.input else []
if args.input and args.perf and (pads or against or stepped):
    parser.error('--input with --perf goes without --pads, --against or several sizes of --pad-function')
if args.check_args:
    sys.exit(0)
if args.trace and not args.read:
    args.flags = f'-DREPORT_TRACE=1 -DSR_PROBE_HOOKS=1 {args.flags}'.strip()
if (args.snap or args.trace or args.input) and not args.read:
    args.flags = f'-DREPORT_SNAPSHOT=1 {args.flags}'.strip()

# What to run for a board on another machine: the local CI's boards are on debian.
ELSEWHERE = (f'.\nA board on debian: tools/ci.py --{"perf" if args.perf else "board"} {args.env}, with the '
             f'same arguments')
ini = configparser.ConfigParser(inline_comment_prefixes=(';',), interpolation=None)
ini.read(os.path.join(repo, 'platformio_local.ini'))
# QEMU has no port, but one run at a time has the checkout's flash (claim_board).
port = f'QEMU in {repo}' if emulated else ini.get(f'env:{args.env}', 'monitor_port', fallback=None)
if not emulated and (not port or (not args.read and not ini.get(f'env:{args.env}', 'upload_port', fallback=None))):
    # A board set up here may be a variant of the env named (Waveshare-S3-Touch-AMOLED-V2).
    variants = [s[4:] for s in ini.sections() if s.startswith(f'env:{args.env}-') and ini.has_option(s, 'monitor_port')]
    here = f'; set up here: {", ".join(variants)}' if variants else ''
    sys.exit(f'board.py: no ports for {args.env} in platformio_local.ini{here}{ELSEWHERE}')

pio = os.environ.get('PIO') or os.path.expanduser('~/.platformio/penv/bin/pio')
if not os.path.exists(pio):
    pio = shutil.which('pio') or sys.exit('board.py: no PlatformIO (PIO, ~/.platformio or pio on the PATH)')

if emulated and not qemu.find():
    sys.exit('board.py: no QEMU: tools/qemu.py --install downloads Espressif\'s')

# A port PlatformIO finds by USB serial number (hwgrep://SER=...) must be plugged in here: fail
# now rather than after a build.
if port.startswith('hwgrep://'):
    from serial.tools import list_ports
    if not any(True for _ in list_ports.grep(port[len('hwgrep://'):])):
        sys.exit(f'board.py: no USB device matches {port[len("hwgrep://"):]}: {args.env} isn\'t plugged into this '
                 f'machine (or a sandbox hides its serial ports){ELSEWHERE}')


def claim_board():
    # Held until this process exits: the file stays open, and isn't inherited by PlatformIO.
    if fcntl is None:
        return None
    folder = '/tmp/sr_backbuffer_boards'
    os.makedirs(folder, mode=0o777, exist_ok=True)
    name = re.sub(r'[^A-Za-z0-9_.-]', '_', port.split('SER=')[-1])
    path = os.path.join(folder, name)
    lock = open(path, 'a+')
    try:
        os.chmod(path, 0o666)
    except OSError:
        pass   # another user's file: it can still be locked
    holder = None
    while True:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
            break
        except BlockingIOError:
            lock.seek(0)
            now = lock.read().strip() or 'a run that hasn\'t said who it is yet'
            if args.no_wait:
                progress(f'{args.env} is in use by {now}')
                sys.exit(2)
            if now != holder:
                progress(f'waiting for {args.env}, in use by {now}')
                holder = now
            time.sleep(1)
    lock.seek(0)
    lock.truncate()
    lock.write(f'pid {os.getpid()} in {repo}, since {time.strftime("%H:%M:%S")}: '
               f'board.py {shlex.join(sys.argv[1:])}\n')
    lock.flush()
    if holder:
        progress(f'{args.env} is free')
    return lock


board_lock = claim_board()


def check_pads(pads, tree, env):
    # Exits unless each pad is in the firmware just built: a function the build doesn't have, or
    # inlines everywhere, takes none, and the timings would be of an unpadded build.
    metadata = json.loads(subprocess.run([pio, 'project', 'metadata', '-e', args.env, '--json-output'], cwd=tree,
                                         env=env, check=True, capture_output=True, text=True).stdout)
    for pad, symbols in pad_function.reached(pads, metadata[args.env]['prog_path']).items():
        name, count = pad.rsplit('=', 1)
        if not symbols:
            sys.exit(f'board.py: no function {name} to pad in the firmware (not in this build, or inlined everywhere)')
        progress(f'padded {", ".join(symbols)} by {count} bytes')


def with_lib_of(rev):
    # The working tree's files, tracked and untracked but not ignored, with REV's lib/ in place of
    # its own, in a temporary folder.
    folder = revision.checkout(repo, rev, progress)
    for name in os.listdir(folder):
        if name != 'lib':
            path = os.path.join(folder, name)
            shutil.rmtree(path) if os.path.isdir(path) and not os.path.islink(path) else os.remove(path)
    files = subprocess.run(['git', '-C', repo, 'ls-files', '-z', '-co', '--exclude-standard'], check=True,
                           capture_output=True).stdout.decode().split('\0')
    for name in filter(None, files):
        source = os.path.join(repo, name)
        if name.split('/')[0] == 'lib' or not os.path.exists(source):
            continue
        os.makedirs(os.path.dirname(os.path.join(folder, name)), exist_ok=True)
        shutil.copy2(source, os.path.join(folder, name))
    shutil.copy(os.path.join(repo, 'platformio_local.ini'), folder)
    return folder


def without_vsync(tree):
    # A revision from before VSYNC_FPS could be 0 doesn't compile with that flag: edits its files,
    # a temporary copy, so that nothing paces its frames.
    path = os.path.join(tree, 'platforms', 'esp32', 'src', 'main_esp32.cpp')
    with open(path, encoding='utf-8') as file:
        text = file.read()
    if '#if VSYNC_FPS > 0' in text:
        return
    start = 'if (config.vsync) { refresh_start(); }'
    if start in text:
        text = '#undef VSYNC_FPS\n' + text.replace(start, 'if (false) { refresh_start(); }')
        with open(path, 'w', encoding='utf-8') as file:
            file.write(text)
    elif 'vsync' in text:
        progress('that revision\'s vsync can\'t be turned off here: its app may be held to a frame rate')


def has_clock_step(tree):
    with open(os.path.join(tree, 'platforms', 'esp32', 'src', 'main_esp32.cpp'), encoding='utf-8') as file:
        return 'CLOCK_STEP_MS' in file.read()


def flash(flags, app=None, tree=repo, at='', pads=()):
    # No other build may delete .pio/build under this one (pio_lock.py).
    with pio_lock.held(tree, 'board.py'):
        build_and_upload(flags, app, tree, at, pads)


def flash_esp_idf(project, settings):
    # Built in Docker, which gets the working tree through a pipe and gives back one image the same way,
    # so that DOCKER_HOST can name another machine's, as in tools/check/esp_idf.sh. The image's own
    # entry point would print on stdout too. The component manager needs the tree's folder to have the
    # component's name.
    progress(f'flashing {args.env} with {project}' + (f', {settings}' if settings else ''))
    with open(os.path.join(repo, 'tools', 'check', 'esp_idf.sh'), encoding='utf-8') as file:
        image = re.search(r'^image=\$\{1:-(.+)\}$', file.read(), re.MULTILINE).group(1)
    files = subprocess.run(['git', '-C', repo, 'ls-files', '-z', '-co', '--exclude-standard'], check=True,
                           capture_output=True).stdout.decode().split('\0')
    build = ('exec 3>&1 1>&2; . "$IDF_PATH/export.sh"; set -e; '
             f'mkdir /sr_backbuffer; cd /sr_backbuffer; tar -x; cd {shlex.quote(project)}; '
             f'printf "%s\\n" {shlex.join(shlex.split(settings))} >> sdkconfig.defaults; '
             'idf.py -D IDF_TARGET=esp32s3 build; idf.py merge-bin -o /image.bin; cat /image.bin >&3')
    port_found = next(list_ports.grep(port[len('hwgrep://'):])).device if port.startswith('hwgrep://') else port
    with tempfile.TemporaryDirectory() as folder:
        with tarfile.open(os.path.join(folder, 'tree.tar'), 'w') as archive:
            for name in files:
                if name and os.path.isfile(os.path.join(repo, name)):
                    archive.add(os.path.join(repo, name), name)
        for command, output in ((['docker', 'run', '--rm', '-i', '-v', 'sr-ccache-esp-idf:/ccache', '-e', 'CCACHE_DIR=/ccache',
                                  '--entrypoint', 'bash', image, '-c', build], 'image.bin'),
                                ([os.path.join(os.path.dirname(pio), 'esptool'), '--chip', 'esp32s3', '--port', port_found,
                                  'write-flash', '0', os.path.join(folder, 'image.bin')], 'esptool.txt')):
            with open(os.path.join(folder, 'tree.tar')) as archive, open(os.path.join(folder, output), 'wb') as file:
                done = subprocess.run(command, stdin=archive, stdout=file, stderr=None if args.verbose else subprocess.PIPE)
            if done.returncode != 0:
                printed = done.stderr or b''
                if output != 'image.bin':
                    with open(os.path.join(folder, output), 'rb') as file:
                        printed = file.read() + printed
                print('\n'.join(printed.decode(errors='replace').splitlines()[-40:]), file=sys.stderr)
                sys.exit(f'board.py: the build or upload failed for {args.env}')


def build_and_upload(flags, app, tree, at, pads):
    # Without flags or app, the normal build: the test app, from the working tree.
    what = ', '.join(filter(None, [app, at, flags, f'{" ".join(pads)} padded' if pads else '']))
    progress(f'flashing {args.env}' + (f' with {what}' if what else ', the normal build'))
    env = {k: v for k, v in os.environ.items() if k not in ('PLATFORMIO_BUILD_FLAGS', 'SR_APP')}
    if pads:
        flags = f'{flags} {pad_function.compiler_flag(pads)}'.strip()
    if flags:
        env['PLATFORMIO_BUILD_FLAGS'] = flags
    if app:
        env['SR_APP'] = app
    command = [pio, 'run', '-e', args.env, '-t', 'upload']
    # PlatformIO's output, kept to look for esptool's errors; with -v, also printed as it comes on
    # stderr, as stdout is the board's alone.
    done = subprocess.Popen(command, cwd=tree, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            text=True, errors='replace')
    output = []
    for line in done.stdout:
        output.append(line)
        if args.verbose:
            sys.stderr.write(line)
            sys.stderr.flush()
    if done.wait() != 0:
        if not args.verbose:
            print(''.join(output[-40:]), end='', file=sys.stderr)
        if any(no_download_mode.search(line) for line in output):
            progress(f'{args.env} did not enter download mode: hold BOOT, press and release RST, release BOOT, '
                     'then run again; or see whether its USB port is the one platformio_local.ini names '
                     '(tools/boards.py)')
        sys.exit(f'board.py: the build or upload failed for {args.env}')
    if pads:
        check_pads(pads, tree, env)


# esptool's errors when the board doesn't answer its bootloader's handshake.
no_download_mode = re.compile(r'No serial data received|Failed to connect')


snap_line = re.compile(r'@@snap (begin (\d+) (\d+) (\w+)|end (\d+) ([0-9a-f]{8}))$')
base64_line = re.compile(r'[A-Za-z0-9+/=]+$')


def write_png(path, width, height, format, pixels):
    # The board's pixels, as they were in its memory, as 8-bit RGB.
    rgb = bytearray(width * height * 3)
    if format == 'xrgb8888':
        rgb[0::3], rgb[1::3], rgb[2::3] = pixels[2::4], pixels[1::4], pixels[0::4]
    else:
        values = struct.unpack(('>' if format == 'rgb565_swapped' else '<') + f'{width * height}H', pixels)
        five = [(v << 3) | (v >> 2) for v in range(32)]
        six = [(v << 2) | (v >> 4) for v in range(64)]
        rgb[0::3] = bytes(five[v >> 11] for v in values)
        rgb[1::3] = bytes(six[(v >> 5) & 63] for v in values)
        rgb[2::3] = bytes(five[v & 31] for v in values)
    stride = width * 3
    rows = b''.join(b'\0' + bytes(rgb[y * stride:(y + 1) * stride]) for y in range(height))

    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0)) +
                chunk(b'IDAT', zlib.compress(rows, 9)) + chunk(b'IEND', b''))


class Snapshot:
    # Asks for a frame until one begins and takes its lines, asking again if one fails.
    ask_seconds = 3

    def __init__(self, board):
        self.board = board
        self.asked = None
        self.begin = None
        self.digits = []
        self.written = False

    def poll(self):
        if self.begin is None and (self.asked is None or time.monotonic() - self.asked > self.ask_seconds):
            self.board.write(b'snap\n')
            self.asked = time.monotonic()

    def take(self, line):
        # True if the line was the snapshot's; it is done once written is set.
        match = snap_line.match(line)
        if match and match.group(2):
            self.begin = (int(match.group(2)), int(match.group(3)), match.group(4))
            self.digits = []
            self.began = time.monotonic()
            return True
        if self.begin is None:
            # The end of a frame begun before this read, or one a reader gave up on.
            return bool(match)
        if match:
            width, height, format = self.begin
            self.begin = None
            pixels = base64.b64decode(''.join(self.digits))
            bytes_per_pixel = 4 if format == 'xrgb8888' else 2
            if (len(pixels) != int(match.group(5)) or len(pixels) != width * height * bytes_per_pixel
                    or zlib.crc32(pixels) != int(match.group(6), 16)):
                progress(f'snap: {len(pixels)} bytes failed their size or crc, asking again')
                self.asked = None
                return True
            write_png(args.snap, width, height, format, pixels)
            progress(f'snap: wrote {args.snap}, {width}x{height} {format}, '
                     f'sent in {time.monotonic() - self.began:.2f} s')
            self.written = True
            return True
        if base64_line.match(line):
            self.digits.append(line)
            return True
        return False


def write_trace(path, mhz, probes, cores, events, allocated):
    # The cores' events, in turn, as Chrome's trace format: a thread for each core, and two
    # counters: the bytes allocated, and their change since the start, as a few KB don't show on a
    # graph of the total. Returns how many blocks were allocated and freed.
    out = []
    blocks = [(0, 0)]   # (ticks, bytes allocated, or freed if negative)
    at = 0
    for thread, (count, name) in enumerate(cores):
        out.append({'ph': 'M', 'name': 'thread_name', 'pid': 1, 'tid': thread, 'args': {'name': name}})
        for ticks, what in struct.iter_unpack('<II', events[at:at + count * 8]):
            ends = what >> 31
            if what & 0x40000000:
                size = what & 0x3fffffff
                blocks.append((ticks, -size if ends else size))
                out.append({'ph': 'i', 's': 't', 'name': 'free' if ends else 'allocate', 'pid': 1, 'tid': thread,
                            'ts': round(ticks / mhz, 3), 'args': {'bytes': size}})
                continue
            name, function, file, line = probes[what & 0x7fffffff]
            event = {'ph': 'E' if ends else 'B', 'name': name, 'pid': 1, 'tid': thread, 'ts': round(ticks / mhz, 3)}
            if not ends:
                # Perfetto shows args; loc is where Tracy's importer reads the source line.
                event['loc'] = f'{file}:{line}'
                event['args'] = {'function': function, 'file': f'{file}:{line}'}
            out.append(event)
        at += count * 8
    # Both cores' in the order they happened: Tracy's importer shows a name in _bytes as a size.
    change = 0
    for ticks, size in sorted(blocks, key=lambda block: block[0]):
        change += size
        for name, value in (('allocated', allocated + change), ('allocated_change', change)):
            out.append({'ph': 'C', 'name': name, 'pid': 1, 'tid': 0, 'ts': round(ticks / mhz, 3),
                        'args': {f'{name}_bytes': value}})
    with open(path, 'w') as f:
        f.write('{"displayTimeUnit": "ns", "traceEvents": [\n' + ',\n'.join(map(json.dumps, out)) + '\n]}\n')
    return sum(size > 0 for _, size in blocks), sum(size < 0 for _, size in blocks)


class Trace:
    # Asks for a trace once the board has run for --trace-after, and takes its lines, asking again
    # if one fails.
    ask_seconds = 3
    send_seconds = 20   # from the board's answer: the recording's 10 seconds at most, and the sending

    def __init__(self, board):
        self.board = board
        self.opened = time.monotonic()
        self.first = None       # when the board's first line came, or 3 s in, as --input's
        self.wait_until = None  # when to ask again
        self.begin = None
        self.written = False

    def poll(self):
        now = time.monotonic()
        if self.first is None:
            self.first = now if missed['bytes'] or now - self.opened >= 3 else None
        elif now - self.first >= args.trace_after and (self.wait_until is None or now > self.wait_until):
            self.board.write(b'trace\n')
            self.begin = None
            self.wait_until = now + self.ask_seconds

    def take(self, line):
        # True if the line was the trace's; it is done once written is set.
        if line.startswith('@@trace '):
            words = line.split(' ', 6)
            if words[1] == 'recording':
                progress('trace: recording')
                self.wait_until = time.monotonic() + self.send_seconds
            elif words[1] == 'begin':
                self.begin = [int(word) for word in line.split()[2:]]
                self.probes, self.cores, self.digits = {}, [], []
            elif self.begin is None:
                pass    # the end of one begun before this read
            elif words[1] == 'probe':
                self.probes[int(words[2])] = (words[4], words[5], words[6], int(words[3]))
            elif words[1] == 'core':
                self.cores.append((int(words[2]), words[3]))
            elif words[1] == 'end':
                self.end(int(words[2]), int(words[3], 16))
            return True
        if self.begin is not None and base64_line.match(line):
            self.digits.append(line)
            return True
        return False

    def end(self, size, crc):
        mhz, frames, micros, ticks, round_trip, drift, allocated = self.begin
        self.begin = None
        events = base64.b64decode(''.join(self.digits))
        if len(events) != size or size != sum(count for count, _ in self.cores) * 8 or zlib.crc32(events) != crc:
            progress(f'trace: {len(events)} bytes failed their size or crc, asking again')
            self.wait_until = None
            return
        allocations, frees = write_trace(args.trace, mhz, self.probes, self.cores, events, allocated)
        what = f'{frames} frames' if frames else 'part of a frame, too long for TRACE_EVENTS or 10 seconds,'
        progress(f'trace: wrote {args.trace}, {what} in {micros / 1e6:.2f} s, '
                 + ', '.join(f'{count} events on the {name}\'s core' for count, name in self.cores)
                 + f', {allocations} blocks allocated and {frees} freed; the cores\' clocks agree to {round_trip / 2 / mhz:.2f} us')
        # A microsecond apart by the end, or the cycles counted not what the clock says.
        if abs(drift) > mhz or abs(ticks / mhz - micros) > 100 + micros / 1000:
            progress(f'trace: its times are wrong: the cores\' counters drifted by {drift / mhz:.1f} us, and counted '
                     f'{ticks / mhz:.0f} us in {micros} us')
        self.written = True


def keep(lines, line):
    # A line of the output, printed at once when nothing can take it back (live).
    lines.append(line)
    if live:
        print(line, flush=True)


def heading():
    what = ', '.join(filter(None, [args.app or args.esp_idf or '', f'at {args.rev}' if args.rev else '',
                                 f'against {args.against}' if args.against else '',
                                 f'against {args.against_lib}\'s lib/' if args.against_lib else '',
                                 f'built with {flags}' if flags else '',
                                 f'{" ".join(args.pad_function)} padded' if args.pad_function else '',
                                 f'{" ".join(args.pad_function_against)} padded in {against}' if args.pad_function_against else '',
                                 f'input {args.input}' if args.input else '',
                                 f'trace after {args.trace_after:g} s' if args.trace else '',
                                 f'lines matching {args.grep}' if args.grep else '']))
    print(f'board.py: begin {args.env}' + (f', {what}' if what else ''), flush=True)


def read(tree):
    # Whole lines only: a read that times out mid-line keeps the part for the next.
    give_up = time.monotonic() + open_seconds
    while True:
        if emulated:
            board = qemu.Emulator(os.path.join(tree, '.pio', 'qemu_flash.bin'), not args.headless, args.app or 'demo')
            break
        try:
            board = serial.serial_for_url(port, 115200, timeout=0.2)
            break
        except (serial.SerialException, OSError):
            if time.monotonic() > give_up:
                raise
            time.sleep(0.5)
    progress(f'reading {args.env} ' + ('until its window is closed or q is typed' if seconds == math.inf else
                                      f'for {seconds:.0f} s at most'))
    deadline = time.monotonic() + seconds
    lines = [] if args.start is None else None
    panics = []
    pending = b''
    capture = Snapshot(board) if args.snap else Trace(board) if args.trace else None
    schedule = collections.deque(inputs)
    began = None    # when --input's script starts: the board's first line, or 3 s in
    opened = time.monotonic()
    with board:
        while time.monotonic() < deadline and not (emulated and board.ended()):
            if capture:
                capture.poll()
            while schedule and began is not None and time.monotonic() - began >= schedule[0][0]:
                command = schedule.popleft()[1]
                board.write(command.encode() + b'\n')
                if lines is not None:
                    keep(lines, f'board.py: input {command}')
            data = board.read(board.in_waiting or 1)
            if began is None and (data or time.monotonic() - opened >= 3):
                began = time.monotonic()
            missed['bytes'] += len(data)
            pending += data
            *complete, pending = pending.split(b'\n')
            for raw in complete:
                line = raw.decode('utf-8', 'replace').rstrip('\r')
                if capture and capture.take(line):
                    if capture.written:
                        return lines or [], 'done', panics
                    continue
                missed['recent'].append(line)
                if panic.search(line):
                    panics.append(line)
                    continue
                starts = args.start is not None and re.search(args.start, line)
                ends = args.until is not None and re.search(args.until, line)
                if starts:
                    lines = []
                if lines is None:
                    continue
                if starts or ends or not args.grep or re.search(args.grep, line):
                    keep(lines, line)
                if ends:
                    return lines, 'done', panics
    missed['started'] = lines is not None
    missed['pending'] = pending.decode('utf-8', 'replace').rstrip('\r')
    return lines or [], ('out of time' if args.until or args.snap or args.trace else 'done'), panics


def report_missed(lines):
    # Why the output may be empty: a wrong filter, a line without a newline, a quiet board.
    if missed['bytes'] == 0:
        progress('nothing came from the board' + (f' in {seconds:.0f} s' if seconds < math.inf else ''))
        # Only when the run expected lines: a build without a REPORT_ flag may print nothing.
        if not args.read and not emulated and (args.until or args.start or args.grep or args.snap or args.trace):
            progress(f'press RST on {args.env}: a board left in download mode after a flash doesn\'t run the new '
                     'build; if it still sends nothing, read longer (--read --seconds 60) to see a panic at boot')
        return
    if not missed['started']:
        progress(f'no line matched --from {args.start}')
    elif not lines and args.grep:
        progress(f'no line matched --grep {args.grep}')
    if missed['pending'] and not lines:
        progress(f'the last line had no newline: {missed["pending"][-200:]!r}')
    if not lines and missed['recent']:
        progress('the last lines read:')
        for line in missed['recent']:
            print(f'  {line}', file=sys.stderr)


timed = re.compile(r'^(perf: .*?)\s+([\d.]+) us\b(?: \(record ([\d.]+), replay ([\d.]+)\))?')


def median(values):
    values = sorted(values)
    middle = len(values) // 2
    return values[middle] if len(values) % 2 else (values[middle - 1] + values[middle]) / 2


def across_placements(runs):
    # One line an entry timed in every run: the median, with those of its record and replay
    # parts on a banded display, the range and each run's time. The other lines (begin, memory,
    # stack, counts) are the first run's, then those of later runs that differ, each with its pad.
    times = collections.defaultdict(dict)
    for pad, lines in runs:
        for line in lines:
            match = timed.match(line)
            if match:
                times[match.group(1)][pad] = tuple(float(v) for v in match.groups()[1:] if v is not None)
    out = []
    for line in runs[0][1]:
        match = timed.match(line)
        if not match:
            out.append(line)
            continue
        each = times[match.group(1)]
        if len(each) != len(runs):
            continue
        values = sorted(v[0] for v in each.values())
        middle = median(values)
        spread = (values[-1] - values[0]) / middle * 100 if middle else 0
        parts = ''
        if all(len(v) == 3 for v in each.values()):
            parts = (f'record {median([v[1] for v in each.values()]):.2f}, '
                     f'replay {median([v[2] for v in each.values()]):.2f}; ')
        out.append(f"{match.group(1):<34} {middle:9.2f} us ({parts}min {values[0]:.2f}, max {values[-1]:.2f}, "
                   f"spread {spread:.1f}%; " + ', '.join(f'{pad}: {each[pad][0]:.2f}' for pad, _ in runs) + ')')
    first = {line for line in runs[0][1] if not timed.match(line)}
    for pad, lines in runs[1:]:
        out += [f'{line} (pad {pad})' for line in lines if not timed.match(line) and line not in first]
    return out


def entry_times(runs):
    # Each entry timed in every run: (median, spread in %, the medians of its record and replay
    # parts or None), over all its times when a run prints it more than once.
    times = collections.defaultdict(list)
    timed_in = collections.defaultdict(set)
    for run, (_, lines) in enumerate(runs):
        for line in lines:
            match = timed.match(line)
            if match:
                times[match.group(1)].append(tuple(float(v) for v in match.groups()[1:] if v is not None))
                timed_in[match.group(1)].add(run)
    out = {}
    for entry, values in times.items():
        if len(timed_in[entry]) == len(runs):
            whole = sorted(v[0] for v in values)
            middle = median(whole)
            parts = None
            if all(len(v) == 3 for v in values):
                parts = (median([v[1] for v in values]), median([v[2] for v in values]))
            out[entry] = (middle, (whole[-1] - whole[0]) / middle * 100 if middle else 0, parts)
    return out


def against_lines(base_runs, new_runs):
    # The second build's lines, each timed entry as REV's time, the new time and the change.
    base, new = entry_times(base_runs), entry_times(new_runs)
    spreads = max(len(base_runs), len(new_runs)) > 1
    out, seen = [], set()
    for line in new_runs[0][1]:
        match = timed.match(line)
        if not match:
            out.append(line)
            continue
        entry = match.group(1)
        if entry in seen or entry not in new:
            continue
        seen.add(entry)
        n, n_spread, n_parts = new[entry]
        if entry not in base:
            out.append(f'{entry:<34} {"":>9}    {n:9.2f} us (new: {against} doesn\'t time it)')
            continue
        b, b_spread, b_parts = base[entry]
        change = (n - b) / b * 100 if b else 0
        notes = []
        if b_parts and n_parts:
            notes.append(f'record {b_parts[0]:.2f} -> {n_parts[0]:.2f}, replay {b_parts[1]:.2f} -> {n_parts[1]:.2f}')
        if spreads:
            notes.append(f'spread {b_spread:.1f}% -> {n_spread:.1f}%')
        out.append(f'{entry:<34} {b:9.2f} -> {n:9.2f} us {change:+6.1f}%'
                   + (f' ({"; ".join(notes)})' if notes else ''))
    out += [f'{entry:<34} {base[entry][0]:9.2f} ->           (gone: only {against} times it)'
            for entry in base if entry not in new]
    return out


frame_rate = re.compile(r'^fps: ([\d.]+)(?: \(to frame (\d+)\))?$')


def frame_rates(lines):
    # What an --fps run printed, but the first, which counts the start-up: {report: frame rate}, by
    # the frame it ends with (--step), as the first ones can be lost while the port opens, or by its
    # place in the run.
    matches = [match for match in map(frame_rate.match, lines) if match]
    return {int(match.group(2) or place): float(match.group(1)) for place, match in enumerate(matches) if place}


def fps_reports():
    # The reports that every run has.
    return sorted(set.intersection(*(set(frame_rates(lines)) for *_, runs in trees for _, lines in runs)))


def fps_lines():
    # The app's entry, summed up as the perf suite's are, then each run's frame rates.
    reports = fps_reports()
    entry = f'perf: {args.app or "demo"} frame'
    entries, rates_of = [], []
    for _, at, _, runs in trees:
        entries.append([])
        for label, lines in runs:
            rates = [frame_rates(lines)[report] for report in reports]
            # The mean of the reports' times, not of their rates: each 2 seconds of the run counts alike.
            us = sum(1e6 / max(rate, 0.1) for rate in rates) / len(rates)
            entries[-1].append((label, [f'{entry:<34} {us:9.2f} us']))
            which = ', '.join(filter(None, [at or 'the working tree', f'padded by {label}' if label is not None else '']))
            rates_of.append(f'fps, {which}: ' + ' '.join(f'{rate:g}' for rate in rates))
    if against:
        return against_lines(*entries) + rates_of
    if len(entries[0]) > 1:
        return across_placements(entries[0]) + rates_of
    return entries[0][0][1]


missed = {}
flags = '' if args.read else args.flags
# Lines print as they come, but with --from, which can start the output again, or --pads, which
# sums the runs up: then at the end.
live = args.start is None and not pads and not against and not stepped
if live:
    heading()
flashed = not args.read and not emulated and bool(flags or args.app or args.esp_idf or args.rev or args.pad_function)
trees = []      # (tree, what flash() says it is at, its functions' pads, runs), REV's first with --against
runs = []
try:
    try:
        if against:
            at = f'at {args.against}' if args.against else f'with lib/ at {args.against_lib}'
            trees.append([revision.checkout(repo, args.against, progress) if args.against else with_lib_of(args.against_lib),
                          at, function_pads_against, []])
        trees.append([revision.checkout(repo, args.rev, progress) if args.rev else repo, f'at {args.rev}' if args.rev else '',
                      function_pads, []])
        if args.step is not None:
            for tree, at, *_ in trees:
                if not has_clock_step(tree):
                    flashed = False     # nothing to put back
                    sys.exit(f'board.py: the build {at} has no CLOCK_STEP_MS, for --step: compare its libraries alone '
                             '(--against-lib), or go without --step')
        for tree, at, steps, runs in trees:
            running = at or 'the working tree'
            if args.fps and tree != repo and '-DVSYNC_FPS=0' in flags:
                without_vsync(tree)
            # Each run: its label, its PLACEMENT_PAD or None, and its functions' pads.
            for label, pad, padded in ([(pad, pad, steps[0][1] if steps else []) for pad in pads]
                                       or [(label, None, padded) for label, padded in steps] or [(None, None, [])]):
                missed.update({'bytes': 0, 'started': True, 'pending': '', 'recent': collections.deque(maxlen=5)})
                if args.esp_idf:
                    flash_esp_idf(args.esp_idf, flags)
                elif not args.read:
                    flash(f'{flags} -DPLACEMENT_PAD={pad}' if pad is not None else flags, args.app, tree, at, padded)
                lines, ended, panics = read(tree)
                runs.append((label, lines))
                if args.fps and not panics and not frame_rates(lines):
                    ended = 'without a frame rate'
                if panics or ended != 'done':
                    break
            if panics or ended != 'done':
                break
    finally:
        if flashed and not args.keep:
            flash('')
finally:
    for tree, _, _, _ in trees:
        if tree != repo:
            shutil.rmtree(tree, ignore_errors=True)
if args.fps and not panics and ended == 'done' and not fps_reports():
    ended = 'without a report that every run has (read for longer: --seconds)'
report_missed(lines)
whole = not panics and ended == 'done'
if args.fps and whole:
    summary = fps_lines()
    if live:
        for line in summary:
            keep(lines, line)
    else:
        lines = summary
    flags += f' at PLACEMENT_PAD {",".join(map(str, pads))}' if pads else ''
elif against and whole:
    lines = against_lines(trees[0][3], trees[1][3])
    flags += f' at PLACEMENT_PAD {",".join(map(str, pads))}' if pads else ''
elif (pads or stepped) and whole:
    lines = across_placements(runs)
    flags += f' at PLACEMENT_PAD {",".join(map(str, pads))}' if pads else ''
elif pads or against or stepped:
    progress(f'stopped in the build {running}' + (f', PLACEMENT_PAD={runs[-1][0]}' if pads else
                                                    f', functions padded by {runs[-1][0]}' if runs[-1][0] else '')
             + ': its output alone follows')
if args.snap and ended != 'done':
    progress('no frame came' + (': --read needs a board running a build with -DREPORT_SNAPSHOT=1 (--snap --keep '
                                'leaves one)' if args.read else ''))
if args.trace and ended != 'done':
    progress('no trace came' + (': --read needs a board running a build with -DREPORT_TRACE=1 (--trace --keep leaves '
                                'one)' if args.read else ''))

if not live:
    heading()
for line in ([] if live else lines) + (['board.py: it panicked:'] + panics if panics else []):
    print(line)
print(f'board.py: end, {"panicked" if panics else ended}')
if args.output:
    with open(args.output, 'w') as f:
        f.write('\n'.join(lines + panics) + '\n')
sys.exit(1 if panics or ended != 'done' else 0)
