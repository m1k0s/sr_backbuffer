#!/usr/bin/env python3
# Flashes an ESP32 board with a build of the test app, reads what it prints on its USB serial
# port, and flashes the normal build back: on the Mac's boards by hand, and on debian's through
# the local CI (tools/ci.py --board, .github/workflows/board.yml).
#
#   tools/board.py ENV --perf [--flags FLAGS]    one run of the perf suite (apps/demo/tests_perf.c)
#   tools/board.py ENV --flags "-DREPORT_STACK=1 -DTEST_3D_SCENE=1" --grep '^stack:' --seconds 20
#   tools/board.py ENV --read --seconds 10       the board as it is, without flashing
#
# --flags are the build's extra flags (PLATFORMIO_BUILD_FLAGS). The output is the lines from the
# last one matching --from (or from the start) to the first matching --until (or for --seconds,
# 30 by default), of them those matching --grep, between "board.py: begin" and "board.py: end"
# lines; a panic's lines are always printed. --perf builds with -DTEST_PERF=1 and reads from
# "perf: begin" to "perf: end", for 600 s at most. Exit status 1 if --until didn't come in time,
# the board panicked, or a build failed. The normal build goes back after a build with flags,
# however the read ended, unless --keep. Progress goes to stderr.
#
# The board is ENV's ports in platformio_local.ini (hwgrep://SER=<serial>: by serial number, as
# the ports swap); an env without them is refused, as PlatformIO would guess another board's
# port. The port is opened as pyserial opens it by default, DTR and RTS raised, which leaves a
# running board alone. Needs pyserial: without it, runs itself again with PlatformIO's Python.
import argparse, configparser, os, re, shlex, shutil, subprocess, sys, time

try:
    import serial
except ImportError:
    pio_python = os.path.expanduser('~/.platformio/penv/bin/python')
    if os.path.exists(pio_python) and sys.executable != pio_python:
        os.execv(pio_python, [pio_python] + sys.argv)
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
        if argv[i] in ('--flags', '--from', '--until', '--grep') and i + 1 < len(argv):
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
parser.add_argument('--perf', action='store_true', help='the perf suite: -DTEST_PERF=1, from "perf: begin" to "perf: end"')
parser.add_argument('--read', action='store_true', help="don't flash: read the board as it is")
parser.add_argument('--keep', action='store_true', help="leave the build on the board")
parser.add_argument('--from', dest='start', metavar='REGEX', help='output from the last line matching this')
parser.add_argument('--until', metavar='REGEX', help='stop after a line matching this')
parser.add_argument('--grep', metavar='REGEX', help='output only the lines matching this')
parser.add_argument('--seconds', type=float, help='read for at most this long (30; 600 with --perf)')
parser.add_argument('--output', metavar='FILE', help='write the output to FILE too')
parser.add_argument('--args-from-head', action='store_true', help="add the HEAD commit's Board-Args trailer (tools/ci.py)")
repo = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
argv = glued(sys.argv[1:])
args = parser.parse_args(argv)
if args.args_from_head:
    args = parser.parse_args(argv + glued(head_args()))
if args.perf:
    args.flags = f'-DTEST_PERF=1 {args.flags}'.strip()
    args.start = args.start or 'perf: begin'
    args.until = args.until or 'perf: end'
seconds = args.seconds or (600 if args.perf else 30)
if args.read and args.flags:
    parser.error('--read flashes nothing, so takes no --flags or --perf')

ini = configparser.ConfigParser(inline_comment_prefixes=(';',), interpolation=None)
ini.read(os.path.join(repo, 'platformio_local.ini'))
port = ini.get(f'env:{args.env}', 'monitor_port', fallback=None)
if not port or (not args.read and not ini.get(f'env:{args.env}', 'upload_port', fallback=None)):
    sys.exit(f'board.py: no ports for {args.env} in platformio_local.ini')

pio = os.environ.get('PIO') or os.path.expanduser('~/.platformio/penv/bin/pio')
if not os.path.exists(pio):
    pio = shutil.which('pio') or sys.exit('board.py: no PlatformIO (PIO, ~/.platformio or pio on the PATH)')


def flash(flags):
    progress(f'flashing {args.env}' + (f' with {flags}' if flags else ', the normal build'))
    env = {k: v for k, v in os.environ.items() if k != 'PLATFORMIO_BUILD_FLAGS'}
    if flags:
        env['PLATFORMIO_BUILD_FLAGS'] = flags
    done = subprocess.run([pio, 'run', '-e', args.env, '-t', 'upload'], cwd=repo, env=env, capture_output=True, text=True)
    if done.returncode != 0:
        print('\n'.join((done.stdout + done.stderr).splitlines()[-40:]), file=sys.stderr)
        sys.exit(f'board.py: the build or upload failed for {args.env}')


def read():
    # Whole lines only: a read that times out mid-line keeps the part for the next.
    give_up = time.monotonic() + open_seconds
    while True:
        try:
            board = serial.serial_for_url(port, 115200, timeout=0.2)
            break
        except (serial.SerialException, OSError):
            if time.monotonic() > give_up:
                raise
            time.sleep(0.5)
    progress(f'reading {args.env} for {seconds:.0f} s at most')
    deadline = time.monotonic() + seconds
    lines = [] if args.start is None else None
    panics = []
    pending = b''
    with board:
        while time.monotonic() < deadline:
            pending += board.read(board.in_waiting or 1)
            *complete, pending = pending.split(b'\n')
            for raw in complete:
                line = raw.decode('utf-8', 'replace').rstrip('\r')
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
                    lines.append(line)
                if ends:
                    return lines, 'done', panics
    return lines or [], ('out of time' if args.until else 'done'), panics


flags = '' if args.read else args.flags
if not args.read:
    flash(flags)
try:
    lines, ended, panics = read()
finally:
    if flags and not args.keep:
        flash('')

what = ', '.join(filter(None, [f'built with {flags}' if flags else '', f'lines matching {args.grep}' if args.grep else '']))
print(f'board.py: begin {args.env}' + (f', {what}' if what else ''))
for line in lines + (['board.py: it panicked:'] + panics if panics else []):
    print(line)
print(f'board.py: end, {"panicked" if panics else ended}')
if args.output:
    with open(args.output, 'w') as f:
        f.write('\n'.join(lines + panics) + '\n')
sys.exit(1 if panics or ended != 'done' else 0)
