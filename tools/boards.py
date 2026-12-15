#!/usr/bin/env python3
# Lists the ESP32 boards (any USB serial device) plugged into this machine and debian, and who is
# using each: the processes that have its port open and the tools/board.py run holding its lock,
# each with its command, its folder and what started it, found by walking up its parents: the
# local CI (act_runner), Gitea, a Claude Code session, Zed, or a manual run, and in which terminal
# or over ssh.
#
#   tools/boards.py            this machine's and debian's
#   tools/boards.py --local    this machine's only
#
# A board is named by its env in this checkout's platformio_local.ini (by USB serial number), and
# the envs there that neither machine has are listed as not plugged in. debian is reached over ssh
# (debian.local), where this script runs from stdin, so debian's checkout needn't be up to date.
# Processes of another user (root's, such as the docker CI runner's) can't be seen. Needs no
# pyserial on Linux; on the Mac, runs itself again with PlatformIO's Python if it has to.
import argparse, configparser, json, os, re, subprocess, sys

# Each line as it comes, into a pipe or a file too, for whoever follows the output.
sys.stdout.reconfigure(line_buffering=True)

try:
    import fcntl
except ImportError:
    fcntl = None   # Windows: board.py takes no lock

host = 'debian.local'
lock_folder = '/tmp/sr_backbuffer_boards'   # tools/board.py's claim_board


def run(*command):
    done = subprocess.run(command, capture_output=True, text=True)
    return done.stdout


def devices():
    # USB serial devices: [{device, serial, location, description}].
    if sys.platform.startswith('linux'):
        found = []
        for name in sorted(os.listdir('/sys/class/tty')):
            usb = os.path.realpath(f'/sys/class/tty/{name}/device')
            if '/usb' not in usb:
                continue
            usb = os.path.dirname(usb)   # the interface's device: serial, product
            def read(field):
                try:
                    with open(os.path.join(usb, field)) as f:
                        return f.read().strip()
                except OSError:
                    return None
            found.append({'device': f'/dev/{name}', 'serial': read('serial'),
                          'location': os.path.basename(usb), 'description': read('product')})
        return found
    try:
        from serial.tools import list_ports
    except ImportError:
        pio_python = os.path.expanduser('~/.platformio/penv/bin/python')
        if os.path.exists(pio_python) and sys.executable != pio_python and sys.argv[0] != '-':
            os.execv(pio_python, [pio_python] + sys.argv)
        sys.exit('boards.py: needs pyserial here (PlatformIO\'s Python has it)')
    return [{'device': p.device, 'serial': p.serial_number, 'location': p.location, 'description': p.description}
            for p in list_ports.comports() if p.vid is not None]


def processes():
    # {pid: (ppid, args)} of every process ps shows.
    table = {}
    for line in run('ps', '-A', '-o', 'pid=,ppid=,args=').splitlines():
        parts = line.split(None, 2)
        if len(parts) >= 2:
            table[int(parts[0])] = (int(parts[1]), parts[2] if len(parts) > 2 else '')
    return table


def openers(paths):
    # The pids that have any of paths open.
    pids = set()
    for line in run('lsof', '-w', '-F', 'p', *paths).splitlines():
        if line.startswith('p'):
            pids.add(int(line[1:]))
    return pids


def folder(pid):
    if sys.platform.startswith('linux'):
        try:
            return os.readlink(f'/proc/{pid}/cwd')
        except OSError:
            return None
    for line in run('lsof', '-w', '-a', '-p', str(pid), '-d', 'cwd', '-F', 'n').splitlines():
        if line.startswith('n'):
            return line[1:]
    return None


def ci_job(pid):
    # A CI job's workflow, run and branch, from its environment (Linux only, the same user's).
    try:
        with open(f'/proc/{pid}/environ', 'rb') as f:
            env = dict(item.split('=', 1) for item in f.read().decode(errors='replace').split('\0') if '=' in item)
    except OSError:
        return None
    if 'GITHUB_WORKFLOW' not in env:
        return None
    return f"{env['GITHUB_WORKFLOW']} run {env.get('GITHUB_RUN_NUMBER', '?')} on {env.get('GITHUB_REF_NAME', '?')}"


# What a process in the chain says about who started the run, matched on its first arguments.
drivers = [('ci', re.compile(r'(^|/)act_runner\b')),
           ('gitea', re.compile(r'(^|/)gitea\b')),
           ('claude', re.compile(r'(^|/)claude( |$)|@anthropic-ai/claude-code|claude-(code|agent)-acp|/Claude\.app/'))]
places = [('Zed', re.compile(r'/Zed\.app/|(^|/)zed(-editor)?( |$)')),
          ('Ghostty', re.compile(r'(?i)ghostty')),
          ('Terminal', re.compile(r'/Terminal\.app/')),
          ('iTerm', re.compile(r'/iTerm\.app/')),
          ('VS Code', re.compile(r'/Visual Studio Code\.app/|(^|/)code( |$)')),
          ('tmux', re.compile(r'(^|/)tmux\b')),
          ('ssh', re.compile(r'(^|/)sshd\b'))]


def started_by(pid, table):
    # The chain from pid up, innermost first, and a label for it.
    chain = []
    seen = set()
    while pid in table and pid not in seen and pid > 1:
        seen.add(pid)
        chain.append((pid, table[pid][1]))
        pid = table[pid][0]
    # Only the program and its first arguments (an interpreter's script): a shell's command text
    # can name anything.
    heads = [' '.join(args.split()[:3]) for _, args in chain]
    driver = place = None
    for (pid, args), head in zip(chain, heads):
        driver = driver or next(((kind, pid, args) for kind, pattern in drivers if pattern.search(head)), None)
        place = place or next((name for name, pattern in places if pattern.search(head)), None)
    where = ' over ssh' if place == 'ssh' else f' in {place}' if place else ''
    if driver is None:
        # A manual run has a terminal, an editor or ssh above it; with none, its parents have exited.
        label = f'a manual run{where}' if place else 'a detached run (its parents have exited)'
    elif driver[0] == 'ci':
        runner = re.search(r'--config\s+(\S+)', driver[2])
        label = 'the local CI' + (f" (runner {os.path.dirname(runner.group(1)) or runner.group(1)})" if runner else '')
    elif driver[0] == 'gitea':
        label = 'Gitea'
    elif any(re.search(r'(^|/)claude (daemon|bg-)', head) for head in heads):
        label = 'a background Claude Code session'
    else:
        label = f'Claude Code{where}'
    return chain, label


def lock_holder(serial):
    # The text a board.py run holding this board's lock wrote, or None if no run holds it.
    if fcntl is None or not serial:
        return None
    path = os.path.join(lock_folder, re.sub(r'[^A-Za-z0-9_.-]', '_', serial))
    try:
        f = open(path)
    except OSError:
        return None
    with f:
        try:
            fcntl.flock(f, fcntl.LOCK_SH | fcntl.LOCK_NB)
            fcntl.flock(f, fcntl.LOCK_UN)
            return None
        except BlockingIOError:
            return f.read().strip() or 'a board.py run that hasn\'t said who it is yet'


def survey():
    # This machine's devices, each with its users and lock.
    table = processes()
    found = devices()
    for d in found:
        paths = [d['device']]
        if d['device'].startswith('/dev/cu.'):
            paths.append('/dev/tty.' + d['device'][len('/dev/cu.'):])
        d['users'] = []
        pids = openers(paths)
        for pid in sorted(pids):
            chain, label = started_by(pid, table)
            if any(p in pids for p, _ in chain[1:]):
                continue   # shares the port with a parent that's listed: a shell's child, say
            d['users'].append({'pid': pid, 'command': table.get(pid, (0, '?'))[1], 'folder': folder(pid),
                               'by': label, 'job': ci_job(pid), 'chain': [args for _, args in chain]})
        d['lock'] = lock_holder(d['serial'])
        if d['lock']:
            # The board.py run itself, which holds the lock while it builds, before it opens the port.
            pid = re.match(r'pid (\d+)', d['lock'])
            if pid and int(pid.group(1)) in table and all(u['pid'] != int(pid.group(1)) for u in d['users']):
                _, label = started_by(int(pid.group(1)), table)
                d['lock_by'] = label
    return found


def remote():
    # debian's survey, from this script run there.
    with open(os.path.abspath(__file__)) as script:
        done = subprocess.run(['ssh', '-o', 'BatchMode=yes', '-o', 'ConnectTimeout=5', host,
                               'p=~/.platformio/penv/bin/python; [ -x $p ] || p=python3; $p - --local --json'],
                              stdin=script, capture_output=True, text=True)
    if done.returncode != 0:
        return None, (done.stderr.strip().splitlines() or ['ssh failed'])[-1]
    return json.loads(done.stdout), None


def home(path):
    return re.sub(r'^/(Users|home)/[^/]+', '~', path) if path else path


def show(name, found, envs, verbose):
    print(f'{name}:' if found else f'{name}: no USB serial devices')
    rows = [[envs.get((d['serial'] or '').upper(), d['description'] or '?'), d['serial'] or '-', d['device'],
             f"usb {d['location'] or '?'}", 'in use' if d['users'] or d['lock'] else 'free'] for d in found]
    widths = [max(len(row[i]) for row in rows) for i in range(4)] if rows else []
    for d, row in zip(found, rows):
        users = d['users']
        print('  ' + '  '.join(cell.ljust(width) for cell, width in zip(row, widths + [0])).rstrip())
        for u in users:
            job = f", {u['job']}" if u['job'] else ''
            print(f"    pid {u['pid']}, {u['by']}{job}: {u['command']}")
            if u['folder']:
                print(f"      in {home(u['folder'])}")
            if verbose:
                for args in u['chain'][1:]:
                    print(f'      < {args[:160]}')
        if d['lock'] and not any(d['lock'].startswith(f"pid {u['pid']} ") for u in users):
            by = f", {d['lock_by']}" if d.get('lock_by') else ''
            print(f"    board.py lock{by}: {home(d['lock'])}")


parser = argparse.ArgumentParser(allow_abbrev=False)
parser.add_argument('--local', action='store_true', help="this machine's boards only, not debian's")
parser.add_argument('--json', action='store_true', help='print the survey as JSON (for the run over ssh)')
parser.add_argument('-v', '--verbose', action='store_true', help="each user's chain of parents")
args = parser.parse_args()

here = survey()
if args.json:
    print(json.dumps(here))
    sys.exit(0)

ini = configparser.ConfigParser(inline_comment_prefixes=(';',), interpolation=None)
ini.read(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'platformio_local.ini'))
envs = {}
for section in ini.sections():
    serial = re.search(r'SER=(\S+)', ini.get(section, 'monitor_port', fallback=''))
    if section.startswith('env:') and serial:
        envs[serial.group(1).upper()] = section[len('env:'):]

seen = {(d['serial'] or '').upper() for d in here}
show(os.uname().nodename.split('.')[0], here, envs, args.verbose)
if not args.local:
    there, problem = remote()
    if there is None:
        print(f'{host}: out of reach ({problem})')
    else:
        show(host.split('.')[0], there, envs, args.verbose)
        seen |= {(d['serial'] or '').upper() for d in there}
missing = [env for serial, env in envs.items() if serial not in seen]
if missing and not args.local:
    print(f"not plugged in: {', '.join(missing)}")
