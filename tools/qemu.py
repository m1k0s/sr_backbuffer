#!/usr/bin/env python3
# Espressif's QEMU, which emulates an ESP32-S3 with a window for its panel: tools/board.py QEMU
# builds an app and runs it there. This finds it, starts it, and installs it:
#
#   tools/qemu.py --install     downloads it (4 to 36 MB) into ~/.espressif (IDF_TOOLS_PATH), where
#                               ESP-IDF's own installer puts it: that one's is used too
#
# It needs libraries that the download doesn't have (LIBRARIES).
#
# The window takes no input, so the terminal that it was started from does: the arrow keys, space,
# enter, escape, and 1 to 4 for the boards' buttons, which go to the app as board.py's --input does;
# q or Ctrl-C quits. A terminal that reports when a key is let go (kitty's keyboard protocol: Ghostty,
# kitty, WezTerm) holds a key for as long as it is down. In another, a key is held while it repeats,
# so it is let go for a moment before the repeats begin. On Windows, --input alone.
import glob, hashlib, os, platform, re, select, shutil, socket, subprocess, sys, tempfile, time, urllib.request
try:
    import termios, tty
except ImportError:
    termios = None   # Windows

VERSION = 'esp_develop_9.2.2_20261109'
URL = f'https://github.com/espressif/qemu/releases/download/{VERSION.replace("_", "-")}/'
# The archives' names and their SHA-256, by platform.system() and platform.machine().
ARCHIVES = {
    ('Darwin', 'arm64'): ('aarch64-apple-darwin', '35d0b68908c90697f997543e0c604d4462b46abff7c4bcb07ba513dcc300c792'),
    ('Darwin', 'x86_64'): ('x86_64-apple-darwin', 'f0d0e055fb4e190cc2c652f0591f74ea00e543acd7b88cde7e34d24f51f87d11'),
    ('Linux', 'aarch64'): ('aarch64-linux-gnu', 'dad4a8f44b5649b1f110963d479a77edb0ad2484cde79403e3a19c50efdd5281'),
    ('Linux', 'x86_64'): ('x86_64-linux-gnu', 'fbc3bffa9fa71192847969a627a584aabe2e86d85bed4902a096ff06c2b8a815'),
    ('Windows', 'AMD64'): ('x86_64-w64-mingw32', '1ffa852b5f80ac6d51cdfac463658323c27a22b94c0d7e74b58065b00b2bf25f'),
}
LIBRARIES = ('the libraries it needs: sudo port install libgcrypt libpixman libsdl2 (MacPorts), '
             'brew install libgcrypt pixman sdl2-compat (Homebrew), or '
             'sudo apt install libgcrypt20 libglib2.0-0 libpixman-1-0 libsdl2-2.0-0 libslirp0')
TOOLS = os.path.join(os.path.expanduser(os.environ.get('IDF_TOOLS_PATH') or '~/.espressif'), 'tools', 'qemu-xtensa')


def find():
    # The newest that is installed, or None. Not a system's own on the PATH: that one has no ESP32-S3.
    found = glob.glob(os.path.join(TOOLS, '*', 'qemu', 'bin', 'qemu-system-xtensa*'))
    return max(found, key=lambda path: [int(n) for n in re.findall(r'\d+', path[len(TOOLS):])], default=None)


def install():
    machine = platform.system(), platform.machine()
    if machine not in ARCHIVES:
        sys.exit(f'qemu.py: Espressif has no build for {" ".join(machine)}')
    name, digest = ARCHIVES[machine]
    folder = os.path.join(TOOLS, VERSION)
    if os.path.exists(folder):
        sys.exit(f'qemu.py: already there: {folder}')
    url = f'{URL}qemu-xtensa-softmmu-{VERSION}-{name}.tar.xz'
    print(f'downloading {url}')
    with urllib.request.urlopen(url) as response:
        archive = response.read()
    if hashlib.sha256(archive).hexdigest() != digest:
        sys.exit('qemu.py: the download isn\'t the file it should be (its SHA-256 differs)')
    os.makedirs(TOOLS, exist_ok=True)
    # Unpacked beside where it goes, so that an interrupted one isn't taken for the whole.
    with tempfile.TemporaryDirectory(dir=TOOLS) as partial:
        subprocess.run(['tar', '-xJf', '-', '-C', partial], input=archive, check=True)
        os.chmod(partial, 0o755)
        shutil.copytree(partial, folder, symlinks=True)
    print(f'installed {find()}')
    started = subprocess.run([find(), '--version'], env=environment(), capture_output=True, text=True)
    if started.returncode != 0:
        sys.exit(f'{started.stderr.strip()}\nqemu.py: it doesn\'t start without {LIBRARIES}')


def environment():
    # The Mac's build names Homebrew's libraries by their paths there: dyld looks for those it doesn't
    # find in these folders, by their names, so MacPorts' do too.
    env = dict(os.environ)
    if sys.platform == 'darwin':
        env.setdefault('DYLD_FALLBACK_LIBRARY_PATH', '/opt/local/lib:/usr/local/lib:/usr/lib')
    return env


class Keys:
    # The terminal's keys, as the commands that poll_commands in main_esp32.cpp takes.
    names = {'A': 'up', 'B': 'down', 'C': 'right', 'D': 'left', '32': 'space', '13': 'enter', '27': 'escape',
             '49': 'button1', '50': 'button2', '51': 'button3', '52': 'button4', '113': 'quit'}
    # A key as kitty's protocol reports it: its code, its modifiers plus 1, and 1 as it is pressed, 2 as
    # it repeats or 3 as it is let go, then u, or a letter in place of the code. Without the protocol an
    # arrow is the letter alone, or after an O. A ? starts the answer of a terminal that has the protocol.
    sequence = re.compile(r'\x1b(?:\[(\??\d*)[\d:]*(?:;(\d*)(?::(\d))?[\d:;]*)?([uABCD])|O([ABCD]))')
    release_seconds = 0.15  # without the protocol, how long after a key's last repeat it is let go

    def __init__(self):
        self.reports_release = False
        self.held = {}      # each key held, and when to let it go (None: when the terminal says)
        self.saved = termios.tcgetattr(sys.stdin)
        tty.setcbreak(sys.stdin)
        self.ask('\x1b[>11u\x1b[?u')    # report events, and every key as a sequence, and say if it will

    def ask(self, text):
        sys.stderr.write(text)
        sys.stderr.flush()

    def close(self):
        self.ask('\x1b[<u')
        termios.tcsetattr(sys.stdin, termios.TCSADRAIN, self.saved)

    def typed(self):
        # The keys in what was typed: (name, event), None for a name that isn't one of ours.
        text = os.read(sys.stdin.fileno(), 1024).decode('utf-8', 'replace')
        while text:
            match = self.sequence.match(text)
            if match:
                code, modifiers, event, letter, plain = match.groups()
                if code and code.startswith('?'):
                    self.reports_release = True
                # Ctrl is 4. The terminal sends no interrupt for Ctrl-C while every key is a sequence.
                control = (int(modifiers or 1) - 1) & 4
                yield 'quit' if control and code == '99' else self.names.get(code if letter == 'u' else letter or plain), int(event or 1)
                text = text[match.end():]
            else:
                yield self.names.get({'\n': '13'}.get(text[0], str(ord(text[0])))), 1
                text = text[1:]

    def read(self):
        for name, event in self.typed():
            if name == 'quit':
                raise KeyboardInterrupt
            if name is None:
                continue
            if event == 3:
                if name in self.held:
                    del self.held[name]
                    yield f'key {name} up'
                continue
            if name not in self.held:
                yield f'key {name} down'
            self.held[name] = None if self.reports_release else time.monotonic() + self.release_seconds

    def let_go(self):
        now = time.monotonic()
        for name in [name for name, until in self.held.items() if until is not None and now >= until]:
            del self.held[name]
            yield f'key {name} up'


class Emulator:
    # An ESP32-S3 running from flash, a file. It reads and writes its serial port as board.py does a
    # board's, through pyserial, and passes on the terminal's keys as it reads.
    in_waiting = 4096       # read takes what there is, up to this

    def __init__(self, flash, window, title):
        self.keys = None
        self.errors = tempfile.TemporaryFile()
        with socket.create_server(('127.0.0.1', 0)) as server:
            # A thread for each core: with one for both, a core that waits for the other can wait for its
            # whole turn, and Ruin Dash goes from 225 frames a second to 40. QEMU can crash as a program
            # writes a lot to flash with one each, so esp_idf.sh has one, but didn't in 80 runs of an app.
            # A restart of the chip ends the run, or a panic would come round again and again.
            self.process = subprocess.Popen(
                [find(), '-machine', 'esp32s3', '-accel', 'tcg,thread=multi', '-no-reboot', '-name', title,
                 '-m', '8M', '-global', 'driver=ssi_psram,property=is_octal,value=true',
                 '-drive', f'file={flash.replace(",", ",,")},if=mtd,format=raw', '-display', 'sdl' if window else 'none',
                 '-monitor', 'none', '-serial', f'tcp:127.0.0.1:{server.getsockname()[1]}'],
                env=environment(), stdin=subprocess.DEVNULL, stdout=self.errors, stderr=self.errors)
            server.settimeout(0.1)
            while True:
                try:
                    self.port = server.accept()[0]
                    break
                except socket.timeout:
                    if self.ended():
                        sys.exit(f'{self.said()}\nboard.py: QEMU didn\'t start. It may be for want of {LIBRARIES}')
        if window and termios and sys.stdin.isatty() and sys.stderr.isatty():
            self.keys = Keys()

    def __enter__(self):
        return self

    def __exit__(self, kind, error, trace):
        if self.keys:
            self.keys.close()
        self.port.close()
        if not self.ended():
            self.process.terminate()
            self.process.wait()
        elif self.process.returncode != 0:
            sys.exit(f'{self.said()}\nboard.py: QEMU itself failed, with status {self.process.returncode}')
        return kind is KeyboardInterrupt    # a way to end it, like closing its window

    def said(self):
        self.errors.seek(0)
        return self.errors.read().decode('utf-8', 'replace').strip()

    def ended(self):
        return self.process.poll() is not None

    def write(self, data):
        try:
            self.port.sendall(data)
        except OSError:
            pass    # it has just ended

    def read(self, count):
        # What has come, or b'' if nothing does in a moment.
        keys = self.keys
        ready = select.select([self.port] + ([sys.stdin] if keys else []), [], [], 0.02 if keys and keys.held else 0.2)[0]
        for command in (list(keys.read()) if sys.stdin in ready else []) + (list(keys.let_go()) if keys else []):
            self.write(command.encode() + b'\n')
        if self.port not in ready:
            return b''
        try:
            data = self.port.recv(count)
        except OSError:
            data = b''
        if not data:
            try:
                self.process.wait(5)    # closed: it is ending
            except subprocess.TimeoutExpired:
                self.process.kill()
        return data


if __name__ == '__main__':
    sys.stdout.reconfigure(line_buffering=True)
    if sys.argv[1:] != ['--install']:
        sys.exit('usage: tools/qemu.py --install')
    install()
