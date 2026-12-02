#!/usr/bin/env python3
# Flashes an ESP32 board with a build of an app (the test app by default), reads what it prints
# on its USB serial port, and flashes the normal build back: on the Mac's boards by hand, and on
# debian's through the local CI (tools/ci.py --board, .github/workflows/board.yml).
#
#   tools/board.py ENV --perf [--flags FLAGS]    one run of the perf suite (apps/demo/tests_perf.c)
#   tools/board.py ENV --flags "-DREPORT_STACK=1 -DTEST_3D_SCENE=1" --grep '^stack:' --seconds 20
#   tools/board.py ENV --read --seconds 10       the board as it is, without flashing
#   tools/board.py ENV --app animation_viewer --flags -DREPORT_FPS=1 --grep '^fps:' --rev master
#
# --flags are the build's extra flags (PLATFORMIO_BUILD_FLAGS), --app the app in apps/ (SR_APP),
# and --rev a revision to build instead of the working tree (from git archive, in a temporary
# folder; fetched first if this clone doesn't have it, as on the local CI's shallow checkout,
# which needs a branch, a tag or a full SHA). The output is the lines from the last one matching
# --from (or from the start) to the first matching --until (or for --seconds, 30 by default), of
# them those matching --grep, between "board.py: begin" and "board.py: end" lines; a panic's
# lines are always printed. --perf builds with -DTEST_PERF=1 and reads from "perf: begin" to
# "perf: end", for 600 s at most. Exit status 1 if --until didn't come in time, the board
# panicked, or a build failed. The normal build goes back after a build with flags, an app or a
# revision, however the read ended, unless --keep: the test app, from the working tree. Progress
# goes to stderr, with what the read missed: nothing from the board, no line matching --from or
# --grep, or a last line with no newline (which --grep never sees).
#
# The board is ENV's ports in platformio_local.ini (hwgrep://SER=<serial>: by serial number, as
# the ports swap); an env without them is refused, as PlatformIO would guess another board's
# port, and one whose port matches no USB device is refused before building. The port is opened
# as pyserial opens it by default, DTR and RTS raised, which leaves a running board alone. Needs
# pyserial: without it, runs itself again with PlatformIO's Python.
import argparse, collections, configparser, os, re, shlex, shutil, subprocess, sys, tempfile, time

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
        if argv[i] in ('--flags', '--from', '--until', '--grep', '--rev') and i + 1 < len(argv):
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
parser.add_argument('--rev', help='build this git revision instead of the working tree')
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
if args.read and (args.flags or args.app or args.rev):
    parser.error('--read flashes nothing, so takes no --flags, --perf, --app or --rev')

ini = configparser.ConfigParser(inline_comment_prefixes=(';',), interpolation=None)
ini.read(os.path.join(repo, 'platformio_local.ini'))
port = ini.get(f'env:{args.env}', 'monitor_port', fallback=None)
if not port or (not args.read and not ini.get(f'env:{args.env}', 'upload_port', fallback=None)):
    sys.exit(f'board.py: no ports for {args.env} in platformio_local.ini')

pio = os.environ.get('PIO') or os.path.expanduser('~/.platformio/penv/bin/pio')
if not os.path.exists(pio):
    pio = shutil.which('pio') or sys.exit('board.py: no PlatformIO (PIO, ~/.platformio or pio on the PATH)')

# A port PlatformIO finds by USB serial number (hwgrep://SER=...) must be plugged in here: fail
# now rather than after a build.
if port.startswith('hwgrep://'):
    from serial.tools import list_ports
    if not any(True for _ in list_ports.grep(port[len('hwgrep://'):])):
        sys.exit(f'board.py: no USB device matches {port[len("hwgrep://"):]}: {args.env} isn\'t plugged into this '
                 'machine (or a sandbox hides its serial ports)')


def checkout(rev):
    # The revision's files in a temporary folder, with the boards' ports.
    def git(*a):
        return subprocess.run(['git', '-C', repo, *a], capture_output=True, text=True)
    if git('cat-file', '-e', f'{rev}^{{commit}}').returncode != 0:
        progress(f'fetching {rev}')
        if git('fetch', '-q', '--depth=1', 'origin', rev).returncode != 0:
            sys.exit(f'board.py: no revision {rev}, here or on origin (which can give only a branch, a tag or a '
                     'full SHA)')
        rev = 'FETCH_HEAD'
    folder = tempfile.mkdtemp(prefix='board_rev_')
    archive = subprocess.Popen(['git', '-C', repo, 'archive', rev], stdout=subprocess.PIPE)
    subprocess.run(['tar', '-x', '-C', folder], stdin=archive.stdout, check=True)
    if archive.wait() != 0:
        sys.exit(f'board.py: git archive {rev} failed')
    shutil.copy(os.path.join(repo, 'platformio_local.ini'), folder)
    return folder


def flash(flags, app=None, tree=repo):
    # Without flags or app, the normal build: the test app, from the working tree.
    what = ', '.join(filter(None, [app, f'at {args.rev}' if tree != repo else '', flags]))
    progress(f'flashing {args.env}' + (f' with {what}' if what else ', the normal build'))
    env = {k: v for k, v in os.environ.items() if k not in ('PLATFORMIO_BUILD_FLAGS', 'SR_APP')}
    if flags:
        env['PLATFORMIO_BUILD_FLAGS'] = flags
    if app:
        env['SR_APP'] = app
    done = subprocess.run([pio, 'run', '-e', args.env, '-t', 'upload'], cwd=tree, env=env, capture_output=True, text=True)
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
            data = board.read(board.in_waiting or 1)
            missed['bytes'] += len(data)
            pending += data
            *complete, pending = pending.split(b'\n')
            for raw in complete:
                line = raw.decode('utf-8', 'replace').rstrip('\r')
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
                    lines.append(line)
                if ends:
                    return lines, 'done', panics
    missed['started'] = lines is not None
    missed['pending'] = pending.decode('utf-8', 'replace').rstrip('\r')
    return lines or [], ('out of time' if args.until else 'done'), panics


def report_missed(lines):
    # Why the output may be empty: a wrong filter, a line without a newline, a quiet board.
    if missed['bytes'] == 0:
        progress(f'nothing came from the board in {seconds:.0f} s')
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


missed = {'bytes': 0, 'started': True, 'pending': '', 'recent': collections.deque(maxlen=5)}
flags = '' if args.read else args.flags
flashed = not args.read and bool(flags or args.app or args.rev)
tree = checkout(args.rev) if args.rev else repo
try:
    if not args.read:
        flash(flags, args.app, tree)
    try:
        lines, ended, panics = read()
    finally:
        if flashed and not args.keep:
            flash('')
finally:
    if tree != repo:
        shutil.rmtree(tree, ignore_errors=True)
report_missed(lines)

what = ', '.join(filter(None, [args.app or '', f'at {args.rev}' if args.rev else '',
                             f'built with {flags}' if flags else '', f'lines matching {args.grep}' if args.grep else '']))
print(f'board.py: begin {args.env}' + (f', {what}' if what else ''))
for line in lines + (['board.py: it panicked:'] + panics if panics else []):
    print(line)
print(f'board.py: end, {"panicked" if panics else ended}')
if args.output:
    with open(args.output, 'w') as f:
        f.write('\n'.join(lines + panics) + '\n')
sys.exit(1 if panics or ended != 'done' else 0)
