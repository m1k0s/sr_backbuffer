#!/usr/bin/env python3
# Reads one run of the perf suite (apps/demo/tests_perf.c) off an ESP32 board's USB serial port,
# from a board already flashed with a perf build (PLATFORMIO_BUILD_FLAGS=-DTEST_PERF=1):
#
#   tools/perf.py ENV [--timeout SECONDS] [--output FILE]
#
# The board is ENV's monitor_port in platformio_local.ini (hwgrep://SER=<serial>: by its serial
# number, as the ports swap). The port is opened as pyserial opens it by default, DTR and RTS
# raised, which leaves a running board alone. Prints the lines from "perf: begin" to
# "perf: end" of the first complete run (and writes them to FILE); exit status 1 if none came
# within SECONDS (600 by default). Needs pyserial: without it, runs itself again with
# PlatformIO's Python, which has it.
import argparse, configparser, os, sys, time

try:
    import serial
except ImportError:
    pio_python = os.path.expanduser('~/.platformio/penv/bin/python')
    if os.path.exists(pio_python) and sys.executable != pio_python:
        os.execv(pio_python, [pio_python] + sys.argv)
    sys.exit('perf.py: needs pyserial (PlatformIO\'s Python has it)')

parser = argparse.ArgumentParser()
parser.add_argument('env')
parser.add_argument('--timeout', type=float, default=600)
parser.add_argument('--output')
args = parser.parse_args()

repo = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ini = configparser.ConfigParser(inline_comment_prefixes=(';',), interpolation=None)
ini.read(os.path.join(repo, 'platformio_local.ini'))
port = ini.get(f'env:{args.env}', 'monitor_port', fallback=None)
if not port:
    sys.exit(f'perf.py: no monitor_port for {args.env} in platformio_local.ini')

lines = None
deadline = time.monotonic() + args.timeout
with serial.serial_for_url(port, 115200, timeout=1) as board:
    while time.monotonic() < deadline:
        line = board.readline().decode('utf-8', 'replace').rstrip('\r\n')
        if 'perf: begin' in line:
            lines = [line]
        elif lines is not None:
            lines.append(line)
            if 'perf: end' in line:
                break
    else:
        sys.exit(f'perf.py: no complete run from {args.env} in {args.timeout:.0f} s')

text = '\n'.join(lines) + '\n'
sys.stdout.write(text)
if args.output:
    with open(args.output, 'w') as f:
        f.write(text)
