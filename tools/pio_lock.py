#!/usr/bin/env python3
# One PlatformIO build at a time in a checkout. A pio run whose settings (the app, the flags)
# differ from the last one's deletes .pio/build, whichever env it builds, and with it the files of
# a build still running there, which then fails. tools/board.py and tools/check/codegen.py --build
# hold this lock while they use .pio, and wait while another has it, saying who:
#
#   with pio_lock.held(tree, 'board.py'): ...
#
# From a shell, it runs a command holding the lock of the checkout it is in, and exits with the
# command's status:
#
#   tools/pio_lock.py pio run -e ENV
#
# The lock is an flock on .pio/sr_lock, so it goes when its process ends, however it ends.
# A pio run started by hand takes no lock. On Windows there is none.
import contextlib, os, subprocess, sys, time
try:
    import fcntl
except ImportError:
    fcntl = None   # Windows: no lock


@contextlib.contextmanager
def held(tree, who):
    if fcntl is None:
        yield
        return
    folder = os.path.join(tree, '.pio')
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, 'sr_lock'), 'a+') as lock:
        told = False
        while True:
            try:
                fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
                break
            except BlockingIOError:
                if not told:
                    lock.seek(0)
                    holder = lock.read().strip() or 'another build'
                    print(f'{who}: waiting for .pio, in use by {holder}', file=sys.stderr, flush=True)
                    told = True
                time.sleep(0.5)
        lock.seek(0)
        lock.truncate()
        lock.write(f'{who} (pid {os.getpid()})\n')
        lock.flush()
        yield


if __name__ == '__main__':
    if len(sys.argv) < 2:
        sys.exit('usage: tools/pio_lock.py COMMAND [ARGUMENT ...]')
    with held(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), os.path.basename(sys.argv[1])):
        status = subprocess.run(sys.argv[1:]).returncode
    sys.exit(status)
