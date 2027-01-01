#!/usr/bin/env python3
# Espressif's QEMU, which emulates an ESP32-S3 with a window for its panel: tools/board.py QEMU
# builds an app and runs it there. This finds it, starts it, and installs it:
#
#   tools/qemu.py --install     downloads it (4 to 36 MB) into ~/.espressif (IDF_TOOLS_PATH), where
#                               ESP-IDF's own installer puts it: that one's is used too
#
# It needs libraries that the download doesn't have (LIBRARIES).
#
# The window takes the arrow keys, space, enter, escape and 1 to 4 for the boards' buttons, which go to
# the app as board.py's --input does. The mouse with its left button down is a finger on a touch screen.
# While the mouse is over the window, the title says that Ctrl-Alt-G frees it: moving it out does too.
#
# The terminal that it was started from takes the same keys (not on Windows) as well as q or Ctrl-C to
# quit. One that reports when a key is let go (kitty's keyboard protocol: Ghostty, kitty, WezTerm) holds
# a key for as long as it is down. In another, a key is held while it repeats, so it is let go for a
# moment before the repeats begin.
import glob, hashlib, os, platform, re, select, shutil, socket, subprocess, sys, tempfile, threading, time, urllib.request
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
    # QEMU asks SDL for the system's shortcuts too, such as Alt-Tab, while the mouse is over its window.
    env.setdefault('SDL_GRAB_KEYBOARD', '0')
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


class Window:
    # The window's keys and mouse, as the commands that Keys gives. The chip has no device that QEMU could
    # give them to, but QEMU traces them all the same, on stderr. The tablet is there for the mouse: with
    # a device that takes positions, even one that isn't connected to the chip, QEMU gives the mouse's in
    # the window. Without one, a click would lock the mouse to the window and give its movements alone.
    arguments = ['-display', 'sdl,show-cursor=on', '-chardev', 'wctablet,id=touch',
                 '-trace', 'input_event_*', '-trace', 'displaysurface_create*']
    names = {'up': 'up', 'down': 'down', 'left': 'left', 'right': 'right', 'spc': 'space', 'ret': 'enter',
             'kp_enter': 'enter', 'esc': 'escape', '1': 'button1', '2': 'button2', '3': 'button3', '4': 'button4'}
    traced = re.compile(r'input_event_key_qcode .*qcode (?P<key>\w+), down (?P<key_down>\d)'
                        r'|input_event_btn .*button (?P<button>[\w-]+), down (?P<button_down>\d)'
                        r'|input_event_abs .*axis (?P<axis>[xy]), value 0x(?P<value>[0-9a-f]+)'
                        r'|(?P<sync>input_event_sync)'
                        r'|displaysurface_create.*? (?P<width>\d+)x(?P<height>\d+)'
                        r'|input_event_|displaysurface_')
    position_range = 0x7fff     # a position's, from one side of the window to the other

    def __init__(self):
        self.held = set()
        self.size = {'x': 1, 'y': 1}        # in the app's pixels, whatever the window is resized to
        self.position = {'x': 0, 'y': 0}    # the mouse's, as QEMU gives it, one axis at a time
        self.pressed = False                # the mouse's button
        self.at = 0, 0                      # the pixel that the mouse was at when QEMU last gave both axes
        self.touched = None                 # the one that the app was last told of, while the finger is down

    def pixel(self, axis):
        # Rounded up, as QEMU rounds a position down. It goes past the window's sides in a drag, below 0 too.
        value = self.position[axis]
        return min(max(-(-value * self.size[axis] // self.position_range), 0), self.size[axis] - 1)

    def off(self):
        # Whether a drag has come to a side of the window. That lifts the finger, as sliding off a screen
        # does: on Linux, QEMU isn't told if the button is let go outside, nor of the click after that.
        return self.at != self.touched and any(at in (0, self.size[axis] - 1) for at, axis in zip(self.at, 'xy'))

    def moved(self):
        if self.touched and self.touched != self.at:
            self.touched = self.at
            yield f'touch move {self.at[0]} {self.at[1]}'

    def read(self, lines, others):
        # The commands in lines of what QEMU says. Those that aren't its trace are added to others. Of moves
        # that come together, only the last: the chip's buffer is 256 bytes, which the app empties once a frame.
        for line in lines:
            match = self.traced.match(line)
            if not match:
                others.append(line)
            elif match['key'] in self.names:
                # It repeats while it is held, and the window losing the focus lets it go.
                name, down = self.names[match['key']], match['key_down'] == '1'
                if down != (name in self.held):
                    (self.held.add if down else self.held.remove)(name)
                    yield f'key {name} {"down" if down else "up"}'
            elif match['button'] == 'left':
                self.pressed = match['button_down'] == '1'
            elif match['axis']:
                value = int(match['value'], 16)
                self.position[match['axis']] = value - (1 << 32) if value >> 31 else value
            elif match['width']:
                self.size = {'x': int(match['width']), 'y': int(match['height'])}
            elif match['sync']:
                # After the button, if it was pressed or let go, and the position that it was at.
                self.at = self.pixel('x'), self.pixel('y')
                if self.pressed and not self.touched:
                    self.touched = self.at
                    yield f'touch down {self.at[0]} {self.at[1]}'
                elif self.touched and (not self.pressed or self.off()):
                    yield from self.moved()
                    self.touched = None
                    self.pressed = False
                    yield 'touch up'
        yield from self.moved()


class Emulator:
    # An ESP32-S3 running from flash, a file. It reads and writes its serial port as board.py does a
    # board's, through pyserial. It passes on the terminal's keys as it reads, and the window's keys and
    # mouse from a thread of their own, as Windows can't wait for a pipe and a socket at once.
    in_waiting = 4096       # read takes what there is, up to this

    def __init__(self, flash, window, title):
        self.keys = None
        self.window = Window() if window else None
        self.errors = []    # the lines that QEMU has said, but for the trace
        self.writing = threading.Lock()
        with socket.create_server(('127.0.0.1', 0)) as server:
            # A thread for each core: with one for both, a core that waits for the other can wait for its
            # whole turn, and Ruin Dash goes from 225 frames a second to 40. QEMU can crash as a program
            # writes a lot to flash with one each, so esp_idf.sh has one, but didn't in 80 runs of an app.
            # A restart of the chip ends the run, or a panic would come round again and again.
            self.process = subprocess.Popen(
                [find(), '-machine', 'esp32s3', '-accel', 'tcg,thread=multi', '-no-reboot', '-name', title,
                 '-m', '8M', '-global', 'driver=ssi_psram,property=is_octal,value=true',
                 '-drive', f'file={flash.replace(",", ",,")},if=mtd,format=raw',
                 '-monitor', 'none', '-serial', f'tcp:127.0.0.1:{server.getsockname()[1]}']
                + (Window.arguments if window else ['-display', 'none']),
                env=environment(), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            self.listener = threading.Thread(target=self.listen, daemon=True)
            self.listener.start()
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

    def listen(self):
        # Until QEMU ends. It connects its serial port before it opens its window, so there is a port by
        # the window's first command.
        pending = b''
        while data := os.read(self.process.stdout.fileno(), 65536):
            *lines, pending = (pending + data).split(b'\n')
            lines = [line.decode('utf-8', 'replace').rstrip('\r') for line in lines]
            if self.window:
                for command in self.window.read(lines, self.errors):
                    self.write(command.encode() + b'\n')
            else:
                self.errors += lines
        self.errors.append(pending.decode('utf-8', 'replace'))

    def said(self):
        # All of it, once it has ended.
        self.listener.join()
        return '\n'.join(self.errors).strip()

    def ended(self):
        return self.process.poll() is not None

    def write(self, data):
        try:
            with self.writing:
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
