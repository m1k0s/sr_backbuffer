# How ci.py, issues.py and land.py reach debian (Gitea's web and API, and git's `local` remote):
# a module they import, not a tool. Directly when this shell can; else through an SSH tunnel on
# localhost, as macOS sometimes takes a session's Local Network access away mid-session ("No
# route to host") while loopback still works. The user runs the tunnel in a terminal of their own:
#
#   ssh -N -L 3000:localhost:3000 -L 2222:localhost:2222 debian.local
import os, socket, sys

host = 'debian.local'
web_port, git_port = 3000, 2222
tunnel = f'ssh -N -L {web_port}:localhost:{web_port} -L {git_port}:localhost:{git_port} {host}'


def listening(name, port):
    try:
        socket.create_connection((name, port), timeout=3).close()
        return True
    except OSError:
        return False


def reach(tool):
    """Returns Gitea's web address, http://debian.local:3000 or CI_URL if set. When debian can't
    be reached and the tunnel is up, returns the tunnel's and sets CI_URL and GIT_SSH_COMMAND for
    this process and the git it runs (git keeps checking debian's own host key); when neither can,
    exits saying how to start the tunnel."""
    if not os.environ.get('CI_URL'):
        if listening(host, web_port):
            return f'http://{host}:{web_port}'
        if not listening('localhost', web_port):
            sys.exit(f"{tool}: can't reach {host}:{web_port}, nor a tunnel to it on localhost. If other "
                     f"shells reach {host}, ask the user to run this in a terminal of their own, then "
                     f"run {tool} again:\n  {tunnel}")
        print(f'{tool}: {host} is out of reach from this shell: going through the tunnel on localhost',
              file=sys.stderr)
        os.environ['CI_URL'] = f'http://localhost:{web_port}'
    if '//localhost:' in os.environ['CI_URL']:
        os.environ.setdefault('GIT_SSH_COMMAND', f'ssh -o HostName=localhost -o HostKeyAlias=[{host}]:{git_port}')
    return os.environ['CI_URL']
