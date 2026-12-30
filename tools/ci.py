#!/usr/bin/env python3
# Runs the local CI (Gitea on debian, tools/ci/) on the working tree as it is, committed or not,
# and waits for the result:
#
#   tools/ci.py                   every build and test (.github/workflows/build.yml)
#   tools/ci.py --board ENV ARGS  tools/board.py ENV ARGS on ENV's board on debian
#                                 (.github/workflows/board.yml)
#   tools/ci.py --perf ENV ARGS   the same with --perf: the perf suite
#   tools/ci.py --run N|URL       follows run N, already started, as if this had started it:
#                                 nothing is pushed (--output FILE and -v still apply); N is the
#                                 number in the run's URL, or the URL itself, a job's too
#   --steps                       then lists each job's steps with their times
#   tools/ci.py --started COMMIT  names the run that pushing COMMIT started, and doesn't follow it
#                                 (tools/land.py, for master's)
#
# A job that fails as the CI's (infrastructure(): a setup step, the network, a killed process
# such as macOS's Killed: 9) is run again, once, if every failed job did, in a run seen going:
# only those jobs, as the run's next attempt. A run already run again, by another ci.py or by
# hand, is followed in its latest attempt. Each job's line names the runner that took it.
#
# A full run that passes records the tree it tested (the working tree's, as a git tree hash) and
# its fingerprint, what CI reads in it (tools/ci_inputs.py: not notes, most tools, nor most
# comments), for tools/land.py. A run that skipped a build or a test, as master's do when what they
# read had passed (build.yml's tested job), is not recorded, as it tested nothing, nor is a run of
# another workflow (follow_github.yml, backup.yml).
#
# Nothing is run again for a tree whose fingerprint has passed, nor for a branch that changes
# nothing CI reads: ci.py says why and exits 0 (--again runs it anyway). Nor is a full run started on
# a branch that lacks commits on master which change what CI reads, as what lands is tested with
# them: it says to bring them in (tools/land.py --sync) and exits 1. --behind runs it anyway, to
# test work that isn't about to land.
#
# A dropped connection is retried for up to 10 minutes (through the tunnel when debian.py finds
# only that); past that, ci.py gives up saying how to resume with --run N. Never rerun the whole
# CI to get a result: a new push to the same branch cancels the run already on it.
#
# A --rev, --against or --against-lib in ARGS that this checkout knows (a short SHA, a local
# branch) goes as its full SHA,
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
# output, a failed run's too (with -v, PlatformIO's from its flash too), then the failed jobs'
# lines again, so that its last lines say what failed, and exit status 1 if any failed, was
# cancelled or had no runner. board.py's arguments are checked here by its own
# parser, then go in the commit's message as a Board-Args trailer. A queued job that no online or
# busy runner has the labels for is reported, not waited for, once that has lasted runner_patience
# (a runner shows as offline for a moment, as while finishing another run's job). Reads the run
# through Gitea's API with
# the user's token: the macOS keychain's item gitea-local, or GITEA_TOKEN. CI_URL is Gitea's
# web, http://debian.local:3000 by default, or a tunnel's when only that reaches it (debian.py).
import argparse, json, os, re, shlex, subprocess, sys, tempfile, time, urllib.error, urllib.request
import ci_inputs, debian

# Each line as it comes, into a pipe or a file too, for whoever follows the output.
sys.stdout.reconfigure(line_buffering=True)

poll = 10          # seconds between looks at the run
log_lines = 30     # of a failed job's log, up to its failed step
patience = 600     # seconds a dropped connection is retried before giving up
runner_patience = 300  # seconds a queued job waits for a runner with its labels to come online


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


def get(path, raw=False, method='GET'):
    # Retries a dropped connection or a server error (Gitea restarting) for `patience` seconds,
    # looking for the tunnel again in between; a client error (4xx) is raised at once. Giving up
    # once the run has started says how to follow it again.
    global api
    deadline = time.time() + patience
    while True:
        request = urllib.request.Request(f'{api}/{path}', headers={'Authorization': f'token {secret}'}, method=method)
        try:
            with urllib.request.urlopen(request, timeout=30) as response:
                body = response.read().decode('utf-8', 'replace')
            return body if raw else json.loads(body)
        except urllib.error.HTTPError as e:
            if e.code == 401:
                sys.exit("ci.py: Gitea refused the token (HTTP 401): the keychain's gitea-local, or GITEA_TOKEN, "
                         "holds one deleted or mistyped; tools/ci/2_first_setup.md says how to replace it")
            if e.code < 500:
                raise
            problem = f'HTTP {e.code}'
        except (OSError, ValueError) as e:    # URLError, timeouts, a body cut short
            problem = str(e)
        if time.time() > deadline:
            resume = ''
            if run is not None:
                again = ['--output', output] if output else []
                again += ['-v'] if '-v' in board_args or '--verbose' in board_args else []
                resume = (f"; run {run['id']} goes on without it: follow it with\n"
                          f"  tools/ci.py --run {run['id']}{' ' + shlex.join(again) if again else ''}\n"
                          f"rather than running the CI again, which would cancel it")
            sys.exit(f'ci.py: debian out of reach for {patience // 60} minutes ({problem}){resume}')
        print(f'ci.py: {problem}; retrying', file=sys.stderr, flush=True)
        time.sleep(15)
        try:
            api = f"{debian.reach('ci.py')}/api/v1/repos/{path_in_gitea}"
        except SystemExit:
            pass


# A line that says why a step failed: a compiler's error, a killed or crashed process.
error_line = re.compile(r'(\berror\b(?!s? generated)|\bfatal\b|Killed: \d|Segmentation fault|Abort trap|panicked|^\w+: changed \()', re.IGNORECASE)


def job_log(job):
    # The job's log, without the runner's timestamps; the index after its first failed step
    # (the runner's line naming it, and its exit code), or its end; the step; the step's first
    # error line, else its first line naming the CI's failure (as when the runner fails to set up
    # an action, before any step), or ''.
    lines = [re.sub(r'^\d{4}-\d\d-\d\dT[\d:.]+Z ', '', line) for line in get(f"actions/jobs/{job['id']}/logs", raw=True).splitlines()]
    end = next((i + 2 for i, line in enumerate(lines) if 'Failure - ' in line), len(lines))
    step = next((line.split('Failure - ', 1)[1] for line in lines[:end] if 'Failure - ' in line), 'the end of its log')
    start = max((i for i, line in enumerate(lines[:end]) if line.startswith('::group::Run ')), default=0)
    first = next((line.strip() for pattern in (error_line, infra_line) for line in lines[start:end]
                  if pattern.search(line) and 'Failure - ' not in line), '')
    return lines, end, step, first


# A failure that is the CI's, not the change's: a setup step, or a network, workspace or killed
# process. ci.py says so, as running it again is the fix, not a change to the code.
infra_step = re.compile(r'^(Set up job|Complete job|Main actions/(checkout|cache|setup-python)|Main pip install)')
infra_line = re.compile(r'no route to host|could not resolve|connection (reset|refused|timed out)|'
                        r'handshake timeout|i/o timeout|temporary failure|Working directory .*/workspace/|apt-get|signal: killed|'
                        r'Killed: 9|no space left|Unable to (pull|reset)|being used by another process',
                        re.IGNORECASE)


def infrastructure(step, first):
    return bool(infra_step.match(step) or infra_line.search(first or ''))


def duration(job):
    # A job or step that never started (skipped, say) has 1970's.
    if not job.get('started_at') or not job.get('completed_at') or job['started_at'].startswith('1970'):
        return ''
    stamp = lambda s: time.mktime(time.strptime(s[:19], '%Y-%m-%dT%H:%M:%S'))
    seconds = int(stamp(job['completed_at']) - stamp(job['started_at']))
    return f' ({seconds // 60} min {seconds % 60} s)' if seconds >= 60 else f' ({seconds} s)'


def run_id(given):
    # --run's N, or a run's or a job's URL as Gitea and ci.py print it, whose number is the run's id.
    found = re.fullmatch(r'(?:\S*/actions/runs/)?(\d+)(?:/jobs/\d+)?/?', given)
    if not found:
        raise argparse.ArgumentTypeError(f'not a run number or URL: {given}')
    return int(found.group(1))


parser = argparse.ArgumentParser(allow_abbrev=False, epilog="Other arguments go to tools/board.py, with --board or --perf.")
parser.add_argument('--board', metavar='ENV', help="run tools/board.py on ENV's board on debian")
parser.add_argument('--perf', metavar='ENV', help='the same with --perf: time the perf suite')
parser.add_argument('--run', metavar='N|URL', type=run_id, help="follow run N (or a run's or a job's URL), already started, pushing nothing")
parser.add_argument('--started', metavar='COMMIT', help='name the run that pushing COMMIT started, and exit')
parser.add_argument('--again', action='store_true', help='run even if this tree has passed before')
parser.add_argument('--behind', action='store_true', help='run though master has changed what CI reads since the branch last had it')
parser.add_argument('--steps', action='store_true', help='at the end, each job\'s steps with their times')
args, board_args = parser.parse_known_args()
run = None
if args.board and args.perf:
    parser.error('--board or --perf, not both')
board = args.board or args.perf
if args.started and (board or args.run or args.again or args.behind or args.steps):
    parser.error('--started goes alone')
if args.behind and (board or args.run):
    parser.error('--behind goes with a full run')
if args.perf:
    board_args = ['--perf'] + board_args
if args.run:
    if board:
        parser.error('--run follows a run as it was started: no --board or --perf')
    shown = [arg for i, arg in enumerate(board_args) if arg not in ('-v', '--verbose', '--output')
             and not arg.startswith('--output=') and (i == 0 or board_args[i - 1] != '--output')]
    if shown:
        parser.error(f'with --run, only --output FILE and -v: not {" ".join(shown)}')
elif board_args and not board:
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


def started_run(commit, branch=None):
    # The run that pushing the commit (to the branch) started, once Gitea has it, or None: not a
    # scheduled one (backup.yml), which runs on master's commit too.
    for _ in range(12):
        runs = [r for r in get(f'actions/runs?head_sha={commit}').get('workflow_runs') or []
                if r.get('event', 'push') == 'push' and (branch is None or r.get('head_branch') == branch)]
        if runs:
            return max(runs, key=lambda r: r['id'])
        time.sleep(5)
    return None


def working_tree():
    # The working tree as a git tree, untracked files too, staged through an index of its own.
    with tempfile.TemporaryDirectory() as scratch:
        env = dict(os.environ, GIT_INDEX_FILE=os.path.join(scratch, 'index'))
        git('read-tree', 'HEAD', env=env)
        git('add', '-A', env=env)
        return git('write-tree', env=env)


tree = None
if not board and not args.run and not args.started:
    tree = working_tree()
    before, exact = ci_inputs.passed_run(tree)
    base = git('merge-base', 'HEAD', 'master')
    why = None
    if before:
        why = f"{'this tree' if exact else 'what CI reads in this tree'} ({tree[:12]}) passed in {before}"
    elif git('branch', '--show-current') != 'master' and not ci_inputs.changed(base, tree):
        why = 'this branch changes nothing that CI reads (tools/ci_inputs.py)'
    if why and not args.again:
        print(f'{why}: nothing to run (--again runs it anyway)')
        print('all passed')
        sys.exit(0)
    untested = ci_inputs.changed(base, 'master')
    if untested and not args.behind:
        sys.exit(f'ci.py: nothing started, as master has changed what CI reads ({ci_inputs.named(untested)}) since this '
                 'branch last had it, and what lands is tested with it: run tools/land.py --sync, then this again '
                 '(--behind runs it as it is, for work that is not about to land)')
# board.py's own parser checks its arguments here, before the push and the wait for a runner.
if board and not args.run:
    checked = subprocess.run([sys.executable, os.path.join(repo, 'tools', 'board.py'), board, '--check-args'] + board_args)
    if checked.returncode != 0:
        sys.exit(checked.returncode)
# board.py on debian can fetch a full SHA, a branch or a tag from origin, but not a short SHA or
# a name only this checkout has: a --rev, --against or --against-lib this checkout knows goes as
# its full SHA.
i = 0
while i < len(board_args):
    arg, given = board_args[i], None
    for option in ('--rev', '--against', '--against-lib'):
        if arg.startswith(option + '='):
            given, width = arg[len(option) + 1:], 1
        elif arg == option and i + 1 < len(board_args):
            given, width = board_args[i + 1], 2
        if given is not None:
            break
    if given is None:
        i += 1
        continue
    full = subprocess.run(['git', '-C', repo, 'rev-parse', '--verify', '-q', given + '^{commit}'],
                          capture_output=True, text=True).stdout.strip()
    if full:
        board_args[i:i + width] = [option, full]
        width = 2
    i += width
path_in_gitea = re.sub(r'\.git$', '', re.sub(r'^[a-z]+://[^/]+/', '', git('remote', 'get-url', 'local')))
web = debian.reach('ci.py')
api = f'{web}/api/v1/repos/{path_in_gitea}'
secret = token()

if args.started:
    commit = git('rev-parse', '--verify', f'{args.started}^{{commit}}')
    found = started_run(commit)
    if found is None:
        sys.exit(f'ci.py: no run started for {commit[:7]}')
    print(f"run {found['id']} on {found.get('head_branch')}: {found.get('html_url', '')}")
    sys.exit(0)
if args.run:
    # A run already started: its branch says whether it is a board's.
    run = get(f'actions/runs/{args.run}')
    branch = run.get('head_branch') or ''
    if branch.startswith('board/'):
        board = branch.split('/')[1]
    else:
        # Its tree, if this checkout has the commit, as when this checkout pushed it.
        found = subprocess.run(['git', '-C', repo, 'rev-parse', '--verify', '-q', f"{run.get('head_sha', '')}^{{tree}}"],
                               capture_output=True, text=True).stdout.strip()
        tree = found or None
else:
    # The working tree as a new commit on HEAD, even when its tree is HEAD's: Gitea starts no run
    # for a commit it has run before, so pushing HEAD itself would find that run again.
    if tree is None:
        tree = working_tree()
    message = f"wip: {checkout}'s working tree"
    if board_args:
        message += f'\n\nBoard-Args: {shlex.join(board_args)}'
    commit = git('commit-tree', tree, '-p', 'HEAD', '-m', message)
    branch = f'board/{board}/{checkout}' if board else f'wip/{checkout}'
    git('push', '-q', '-f', 'local', f'{commit}:refs/heads/{branch}')
    print(f'pushed {commit[:7]} to {branch}' + (f' for board.py {shlex.join(board_args)}' if board_args else ''))

    run = started_run(commit, branch)
    if run is None:
        sys.exit(f'ci.py: no run started for {commit[:7]} (does a workflow run on pushes to {branch}?)')
print(f"run {run['id']} on {branch}: {run.get('html_url', '')}")

# Its jobs, until each has ended or has no runner to take it. When every job that failed failed
# as the CI's (infrastructure()), as when macOS kills a build (Killed: 9), those jobs run again,
# once, as the run's next attempt, and that attempt is followed: the jobs that passed are not run
# again.
attempt = run.get('run_attempt') or 1
retried = attempt > 1  # a run already run again, as by hand, is not run again here
live = not args.run    # a run seen going: one that had ended when --run found it is only reported
reported = set()
failed = []
failed_lines = []  # their lines, again at the end: what `ci.py | tail` shows after the logs
infra = []         # whether each failed job failed as the CI's
unfinished = []    # the names of jobs cancelled, or with no runner to take them
unserved = {}      # job id: when it was first seen queued with no runner for its labels
while True:
    jobs = get(f"actions/runs/{run['id']}/attempts/{attempt}/jobs").get('jobs') or []
    live = live or any(job['status'] != 'completed' for job in jobs)
    # A runner busy with a job is waited for, whatever its status says.
    runners = [r for r in (get('actions/runners').get('runners') or [])
               if r.get('status') == 'online' or r.get('busy')]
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
                infra.append(infrastructure(step, first))
                if infra[-1]:
                    why += ' (the CI\'s, it seems: run it again before changing code)'
            elif word == 'cancelled':
                unfinished.append(job['name'])
            # The runner names the machine, and which of a machine's runners: a job's failure may
            # be its runner's, as when one takes more jobs at once than it should.
            on = f" on {job['runner_name']}" if job.get('runner_name') else ''
            line = f"  {word:<10}{job['name']}{on}{duration(job)}{why}"
            print(line, flush=True)
            if word == 'FAILED':
                failed_lines.append(line)
            reported.add(job['id'])
        elif job['status'] not in ('queued', 'waiting') or any(set(job.get('labels', [])) <= labels for labels in online):
            unserved.pop(job['id'], None)
            waiting += 1
        elif time.time() - unserved.setdefault(job['id'], time.time()) >= runner_patience:
            print(f"  {'no runner':<10}{job['name']} ({', '.join(job.get('labels', []))})", flush=True)
            unfinished.append(job['name'])
            reported.add(job['id'])
        else:
            waiting += 1
    if jobs and waiting == 0:
        if not (failed and all(infra) and not unfinished and not retried and live):
            break
        retried = True
        names = sorted({job['name'] for job in failed})
        try:
            get(f"actions/runs/{run['id']}/rerun-failed-jobs", raw=True, method='POST')
            print(f"rerunning {', '.join(names)} in run {run['id']}: the CI's failure, it seems", flush=True)
        except urllib.error.HTTPError as e:
            # Refused when another ci.py, or someone by hand, has rerun it first: that attempt is
            # followed. Otherwise, as for a token that only reads (read:repository, HTTP 403), the
            # run is reported as it is, with Gitea's reason.
            if (get(f"actions/runs/{run['id']}").get('run_attempt') or 1) <= attempt:
                reason = e.read().decode('utf-8', 'replace')
                try:
                    reason = json.loads(reason).get('message') or reason
                except (ValueError, AttributeError):
                    pass
                hint = '; the token needs write:repository' if e.code == 403 else ''
                print(f"not rerunning {', '.join(names)}: Gitea refused (HTTP {e.code}: {reason.strip()[:200]}{hint})", flush=True)
                break
            print(f"{', '.join(names)}: run {run['id']} was already run again: following its latest attempt", flush=True)
        for _ in range(30):
            latest = get(f"actions/runs/{run['id']}").get('run_attempt') or 1
            if latest > attempt:
                break
            time.sleep(2)
        else:
            sys.exit(f"ci.py: run {run['id']} started no new attempt; follow it with tools/ci.py --run {run['id']}")
        attempt = latest
        # The new attempt's jobs that have ended are those carried over from the last: not
        # reported again.
        reported = {job['id'] for job in get(f"actions/runs/{run['id']}/attempts/{attempt}/jobs").get('jobs') or []
                    if job['status'] == 'completed' and job['name'] not in names}
        failed, failed_lines, infra, unserved = [], [], [], {}
        continue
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
# With --steps, each job's steps and their times, from the job's record rather than its log.
if args.steps:
    for job in jobs:
        print(f"\n{job['name']}{duration(job)}:")
        for step in job.get('steps') or []:
            word = {'success': 'ok', 'skipped': 'skipped', 'failure': 'FAILED'}.get(step.get('conclusion'), step.get('conclusion') or step.get('status', ''))
            print(f"  {word:<10}{step['name']}{duration(step)}")
if failed:
    print(f"\nfailed in run {run['id']}:")
    print('\n'.join(failed_lines))
elif unfinished:
    print(f"not all passed: {', '.join(unfinished)} didn't run to the end")
else:
    print('all passed')
    # Every branch's run skips these two and GitHub's sanitize_parts ('sanitize 1 of 3'); one that
    # skipped another job took its result as known.
    skipped = sorted({job['name'] for job in jobs if job.get('conclusion') == 'skipped' and not job['name'].startswith('sanitize ')} - {'tested', 'coverage'})
    workflow = (run.get('path') or '').split('@')[0]    # Gitea's build.yml@refs/heads/master
    if not board:
        if workflow != 'build.yml':
            print(f"not recorded as a pass, as {workflow or 'its workflow, which Gitea does not name,'} tests nothing: only build.yml does")
        elif skipped:
            print(f"not recorded as a pass, as the run skipped {', '.join(skipped)}")
        elif tree:
            ci_inputs.record(tree, run['id'], branch)
sys.exit(1 if failed or unfinished else 0)
