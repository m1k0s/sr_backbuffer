#!/usr/bin/env python3
# Runs the local CI (Gitea on debian, tools/ci/) on the working tree as it is, committed or not,
# and waits for the result:
#
#   tools/ci.py                   every build and test (.github/workflows/build.yml)
#   tools/ci.py --board ENV ARGS  tools/board.py ENV ARGS on ENV's board on debian
#                                 (.github/workflows/board.yml)
#   tools/ci.py --perf ENV ARGS   the same with --perf: the perf suite
#
# A --rev in ARGS that this checkout knows (a short SHA, a local branch) goes as its full SHA,
# which debian's shallow clone can fetch; the commit must be on `local` for it to. --output FILE
# is written here, from the job's log, not by board.py on debian.
#
# e.g. tools/ci.py --perf T-Display-S3-AMOLED-touch --flags "-DINCLUDE_MAIN -DINCLUDE_CANVAS"
#      tools/ci.py --board T-Display-S3 --flags "-DREPORT_STACK=1" --grep '^stack:' --seconds 20
#
# Pushes a commit of the working tree (untracked files too, ignored ones not) to the `local`
# remote as wip/<checkout> (board/<env>/<checkout> for --board and --perf), leaving the branch,
# index and stash alone, then follows the run that push starts: a line per job as it ends (a
# failed one's with its failed step and first error), a failed job's last lines, board.py's
# output, a failed run's too (with -v, PlatformIO's from its flash too), and exit status 1 if
# any failed, was cancelled or had no runner. board.py's arguments are checked here by its own
# parser, then go in the commit's message as a Board-Args trailer. A job no online runner has the
# labels for is reported, not waited for. Reads the run through Gitea's API with
# the user's token: the macOS keychain's item gitea-local, or GITEA_TOKEN. CI_URL is Gitea's
# web, http://debian.local:3000 by default, or a tunnel's when only that reaches it (debian.py).
import argparse, json, os, re, shlex, subprocess, sys, tempfile, time, urllib.request
import debian

poll = 10          # seconds between looks at the run
log_lines = 30     # of a failed job's log, up to its failed step


def git(*args, env=None):
    return subprocess.run(['git', '-C', repo] + list(args), check=True, capture_output=True, text=True,
                          env=env).stdout.strip()


def token():
    if os.environ.get('GITEA_TOKEN'):
        return os.environ['GITEA_TOKEN']
    found = subprocess.run(['security', 'find-generic-password', '-s', 'gitea-local', '-w'], capture_output=True, text=True)
    if found.returncode != 0 or not found.stdout.strip():
        sys.exit('ci.py: no Gitea token (the keychain item gitea-local, or GITEA_TOKEN)')
    return found.stdout.strip()


def get(path, raw=False):
    request = urllib.request.Request(f'{api}/{path}', headers={'Authorization': f'token {secret}'})
    with urllib.request.urlopen(request, timeout=30) as response:
        body = response.read().decode('utf-8', 'replace')
    return body if raw else json.loads(body)


# A line that says why a step failed: a compiler's error, a killed or crashed process.
error_line = re.compile(r'(\berror\b(?!s? generated)|\bfatal\b|Killed: \d|Segmentation fault|Abort trap|panicked|^\w+: changed \()', re.IGNORECASE)


def job_log(job):
    # The job's log, without the runner's timestamps; the index after its first failed step
    # (the runner's line naming it, and its exit code), or its end; the step; the step's first
    # error line, or ''.
    lines = [re.sub(r'^\d{4}-\d\d-\d\dT[\d:.]+Z ', '', line) for line in get(f"actions/jobs/{job['id']}/logs", raw=True).splitlines()]
    end = next((i + 2 for i, line in enumerate(lines) if 'Failure - ' in line), len(lines))
    step = next((line.split('Failure - ', 1)[1] for line in lines[:end] if 'Failure - ' in line), 'the end of its log')
    start = max((i for i, line in enumerate(lines[:end]) if line.startswith('::group::Run ')), default=0)
    first = next((line.strip() for line in lines[start:end] if error_line.search(line) and 'Failure - ' not in line), '')
    return lines, end, step, first


def duration(job):
    # A job that never started (skipped, say) has 1970's.
    if not job.get('started_at') or not job.get('completed_at') or job['started_at'].startswith('1970'):
        return ''
    stamp = lambda s: time.mktime(time.strptime(s[:19], '%Y-%m-%dT%H:%M:%S'))
    seconds = int(stamp(job['completed_at']) - stamp(job['started_at']))
    return f' ({seconds // 60} min {seconds % 60} s)' if seconds >= 60 else f' ({seconds} s)'


parser = argparse.ArgumentParser(allow_abbrev=False, epilog="Other arguments go to tools/board.py, with --board or --perf.")
parser.add_argument('--board', metavar='ENV', help="run tools/board.py on ENV's board on debian")
parser.add_argument('--perf', metavar='ENV', help='the same with --perf: time the perf suite')
args, board_args = parser.parse_known_args()
if args.board and args.perf:
    parser.error('--board or --perf, not both')
board = args.board or args.perf
if args.perf:
    board_args = ['--perf'] + board_args
if board_args and not board:
    parser.error(f'unrecognised arguments: {" ".join(board_args)}')
if any('\n' in arg for arg in board_args):
    parser.error("board.py's arguments are one line each")
# --output FILE is written here, from the job's log: board.py on debian can't write a path here.
output = None
for i, arg in enumerate(board_args):
    if arg == '--output' and i + 1 < len(board_args) or arg.startswith('--output='):
        output = arg[len('--output='):] if arg.startswith('--output=') else board_args[i + 1]
        del board_args[i:i + (1 if arg.startswith('--output=') else 2)]
        break
repo = subprocess.run(['git', 'rev-parse', '--show-toplevel'], check=True, capture_output=True, text=True).stdout.strip()
checkout = os.path.basename(repo)
# board.py's own parser checks its arguments here, before the push and the wait for a runner.
if board:
    checked = subprocess.run([sys.executable, os.path.join(repo, 'tools', 'board.py'), board, '--check-args'] + board_args)
    if checked.returncode != 0:
        sys.exit(checked.returncode)
# board.py on debian can fetch a full SHA, a branch or a tag from origin, but not a short SHA or
# a name only this checkout has: a --rev this checkout knows goes as its full SHA.
for i, arg in enumerate(board_args):
    given = arg[len('--rev='):] if arg.startswith('--rev=') else \
        board_args[i + 1] if arg == '--rev' and i + 1 < len(board_args) else None
    if given is not None:
        full = subprocess.run(['git', '-C', repo, 'rev-parse', '--verify', '-q', given + '^{commit}'],
                              capture_output=True, text=True).stdout.strip()
        if full:
            board_args[i:i + (1 if arg.startswith('--rev=') else 2)] = ['--rev', full]
        break
path =re.sub(r'\.git$', '', re.sub(r'^[a-z]+://[^/]+/', '', git('remote', 'get-url', 'local')))
web = debian.reach('ci.py')
api = f'{web}/api/v1/repos/{path}'
secret = token()

# The working tree as a commit on HEAD, staged through an index of its own.
with tempfile.TemporaryDirectory() as scratch:
    env = dict(os.environ, GIT_INDEX_FILE=os.path.join(scratch, 'index'))
    git('read-tree', 'HEAD', env=env)
    git('add', '-A', env=env)
    tree = git('write-tree', env=env)
commit = git('rev-parse', 'HEAD')
if tree != git('rev-parse', 'HEAD^{tree}') or board_args:
    message = f"wip: {checkout}'s working tree"
    if board_args:
        message += f'\n\nBoard-Args: {shlex.join(board_args)}'
    commit = git('commit-tree', tree, '-p', 'HEAD', '-m', message)
branch = f'board/{board}/{checkout}' if board else f'wip/{checkout}'
git('push', '-q', '-f', 'local', f'{commit}:refs/heads/{branch}')
print(f'pushed {commit[:7]} to {branch}' + (f' for board.py {shlex.join(board_args)}' if board_args else ''))

# The run the push started.
run = None
for _ in range(12):
    runs = [r for r in get(f'actions/runs?head_sha={commit}').get('workflow_runs') or [] if r.get('head_branch') == branch]
    if runs:
        run = max(runs, key=lambda r: r['id'])
        break
    time.sleep(5)
if run is None:
    sys.exit(f'ci.py: no run started for {commit[:7]} (does a workflow run on pushes to {branch}?)')
print(f"run {run['id']}: {run.get('html_url', '')}")

# Its jobs, until each has ended or has no runner to take it.
reported = set()
failed = []
unfinished = []    # the names of jobs cancelled, or with no runner to take them
while True:
    jobs = get(f"actions/runs/{run['id']}/jobs").get('jobs') or []
    runners = [r for r in (get('actions/runners').get('runners') or []) if r.get('status') == 'online']
    online = [{label['name'] for label in r.get('labels', [])} for r in runners]
    waiting = 0
    for job in jobs:
        if job['id'] in reported:
            continue
        if job['status'] == 'completed':
            conclusion = job.get('conclusion') or 'unknown'
            word = {'success': 'ok', 'skipped': 'skipped', 'cancelled': 'cancelled'}.get(conclusion, 'FAILED')
            why = ''
            if word == 'FAILED':
                failed.append(job)
                _, _, step, first = job_log(job)
                why = f': {step}' + (f': {first[:200]}' if first else '')
            elif word == 'cancelled':
                unfinished.append(job['name'])
            print(f"  {word:<10}{job['name']}{duration(job)}{why}", flush=True)
            reported.add(job['id'])
        elif job['status'] in ('queued', 'waiting') and not any(set(job.get('labels', [])) <= labels for labels in online):
            print(f"  {'no runner':<10}{job['name']} ({', '.join(job.get('labels', []))})", flush=True)
            unfinished.append(job['name'])
            reported.add(job['id'])
        else:
            waiting += 1
    if jobs and waiting == 0:
        break
    time.sleep(poll)

# A failed job's output up to its first failed step (the runner's line naming it, and its exit
# code), or the end of its log if no step failed.
for job in failed:
    lines, end, step, _ = job_log(job)
    print(f"\n== {job['name']}: {step}")
    print('\n'.join(lines[max(0, end - log_lines):end]))
# board.py's output, from its job's log: with -v, from its first flash, PlatformIO's output too.
# A run that failed, as when the board panicked, shows it too, to the end of the log if
# board.py's end line never came: what the board printed before a panic.
if board:
    first = 'board.py: flashing' if '-v' in board_args or '--verbose' in board_args else 'board.py: begin'
    for job in jobs:
        lines = [re.sub(r'^\d{4}-\d\d-\d\dT[\d:.]+Z ', '', line) for line in get(f"actions/jobs/{job['id']}/logs", raw=True).splitlines()]
        begin = next((i for i, line in enumerate(lines) if line.startswith(first)), None)
        end = next((i for i, line in enumerate(lines) if line.startswith('board.py: end') and begin is not None and i > begin), None)
        if begin is not None and end is None and job in failed:
            end = len(lines) - 1
        if begin is not None and end is not None:
            print('\n' + '\n'.join(lines[begin:end + 1]))
            # What board.py --output writes: the board's lines, without board.py's own; none if
            # the board never began, as when a build or flash failed.
            start = next((i for i in range(begin, end) if lines[i].startswith('board.py: begin')), None)
            if output and start is not None:
                with open(output, 'w') as f:
                    f.write('\n'.join(line for line in lines[start + 1:end] if line != 'board.py: it panicked:') + '\n')
                print(f'wrote {output}')
if failed:
    print('failed')
elif unfinished:
    print(f"not all passed: {', '.join(unfinished)} didn't run to the end")
else:
    print('all passed')
sys.exit(1 if failed or unfinished else 0)
