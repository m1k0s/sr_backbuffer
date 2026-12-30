#!/usr/bin/env python3
"""Retrospectives of agent sessions: what their Claude Code transcripts say cost turns and tokens.

  tools/retro.py digest [SESSION ...] [--issue N] [--branch NAME] [--since 7d] [--pending]
                          a compact digest of sessions for a retro (the /retro skill); with no
                          selection, the flagged sessions since the last retro (--pending)
  tools/retro.py turns SESSION [REGEX] [--width N] [--results N]
                          a session's turns, to find what the digest's numbers come from: a line
                          for each prompt, message and tool call (those matching REGEX), with its
                          turn, time and context; --results adds the start of each call's result
  tools/retro.py record [TRANSCRIPT ...] [--since 7d]
                          one line per session, its numbers and flags, into the log; with no
                          transcript, the SessionEnd hook's JSON on stdin names it
  tools/retro.py pending  records the sessions not yet logged, then says when flagged sessions
                          wait for a retro (the SessionStart hook)
  tools/retro.py mark     a retro is done: pending counts from now
  tools/retro.py log [--since 30d]
                          the logged sessions, one line each, to see a trend

SESSION is a session id or its first characters, or a transcript's path. Transcripts are found in
$CLAUDE_CONFIG_DIR/projects (every ~/.claude*/projects when it is unset), in the folders of this
checkout and of every worktree beside it. The log is retro.jsonl in the git common directory:
every worktree shares it and it is never committed. A session forked from another counts only
what it added.

  tools/retro.py digest --issue 311           the sessions that worked on #311
  tools/retro.py digest d40bf420              one session
  tools/retro.py turns d40bf420 'board\\.py|fps'          its board runs, and what it said of them
  tools/retro.py turns d40bf420 'codegen' --results 2000   what codegen.py printed
  tools/retro.py record --since 7d            fill the log with the last week's sessions
"""

import argparse
import collections
import datetime
import glob
import json
import os
import re
import subprocess
import sys

# A session is flagged for a retro when it crosses one of these: about a fifth of sessions do.
# ci_runs and ci_failed count the builds that tools/ci.py started, not its --board and --perf runs, nor
# the runs it only followed or named (--run, --started), such as master's.
FLAG_RULES = (
    ('ci_failed', lambda s: s['ci_failed'] >= 2),
    ('ci_runs', lambda s: s['ci_runs'] >= 5),
    ('guard', lambda s: s['guard'] >= 3),
    ('errors', lambda s: s['errors'] >= 10),
    ('denied', lambda s: s['denied'] > 0),
    ('context', lambda s: s['peak'] > 300_000),
    ('compacted', lambda s: s['compactions'] > 0),
    ('repeats', lambda s: bool(s['repeats'])),
    ('big_output', lambda s: bool(s['big']) and s['big'][0][0] > 40_000),
    ('friction', lambda s: any(not re.match(NO_FRICTION, line, re.I) for line in s['friction'])),
)
PENDING_DAYS = 14      # sessions older than this are neither caught up nor waiting
MIN_TURNS = 5          # below this a session is a question, not work: never flagged
REPEAT_MIN = 4          # the same command this many times is a loop worth a look

GUARD = ('Refusing to run', 'too complex to verify')
DENIED = ("doesn't want to proceed", 'was rejected', 'user denied', 'Permission to use',
          'was denied by')   # the user, a permission rule or auto mode's classifier
INTERRUPTED = '[Request interrupted by user'
CI_BUILD = r'(^|python3\s+|[;&|]\s*)tools/ci\.py(?!\s+(-h|--board|--perf|--run|--started))'
FINAL_LINE = r'\s*\**(friction|result|failed):\**\s*(.*)'
NO_FRICTION = r'\W*(none|nothing)\b|\W*$'     # a friction line that says there was none


def git(cwd, *args):
    result = subprocess.run(['git'] + list(args), cwd=cwd, capture_output=True, text=True)
    return result.stdout.strip() if result.returncode == 0 else None


def common_dir():
    # From this script's folder, not the session's, which landing its branch may have removed.
    path = git(os.path.dirname(os.path.abspath(__file__)), 'rev-parse', '--path-format=absolute',
               '--git-common-dir')
    if not path:
        sys.exit('retro.py: not in a git checkout')
    return path


def log_path():
    return os.path.join(common_dir(), 'retro.jsonl')


def transcripts():
    """Every transcript of this checkout and the worktrees beside or inside it, oldest first."""
    root = os.path.dirname(common_dir())
    slug = re.sub(r'[^A-Za-z0-9]', '-', root)
    # Each account has its own config folder (~/.claude-personal, ~/.claude-rif, ...), but the
    # log is shared, so look in all of them as well as CLAUDE_CONFIG_DIR, which may be elsewhere.
    configs = {os.path.realpath(c) for c in glob.glob(os.path.expanduser('~/.claude*/'))}
    if os.environ.get('CLAUDE_CONFIG_DIR'):
        configs.add(os.path.realpath(os.environ['CLAUDE_CONFIG_DIR']))
    paths = [p for c in configs
             for p in glob.glob(os.path.join(c, 'projects', slug + '*', '*.jsonl'))]
    # A session copied into another account's folder is one session: the copy changed last.
    newest = {os.path.basename(p): p for p in sorted(paths, key=os.path.getmtime)}
    return sorted(newest.values(), key=os.path.getmtime)


def when(stamp):
    return datetime.datetime.fromisoformat(stamp.replace('Z', '+00:00')).astimezone()


def text_of(content):
    if isinstance(content, str):
        return content
    if isinstance(content, list):
        return '\n'.join(x.get('text', '') for x in content
                         if isinstance(x, dict) and x.get('type') == 'text')
    return ''


def one_line(text, width):
    text = ' '.join(text.split())
    return text if len(text) <= width else text[:width - 1] + '…'


def describe(name, tool_input):
    if name == 'Bash':
        return one_line(tool_input.get('command', ''), 90)
    for key in ('file_path', 'path', 'pattern', 'url', 'skill', 'description'):
        if key in tool_input:
            return f'{name} {one_line(str(tool_input[key]), 80)}'
    return name


def usage_of(path):
    """Requests, cache reads and output tokens of a transcript, each request once."""
    seen, read, out = set(), 0, 0
    for line in open(path, errors='replace'):
        if '"usage"' not in line:
            continue
        record = json.loads(line)
        key = record.get('requestId') or record.get('message', {}).get('id')
        usage = record.get('message', {}).get('usage')
        if record.get('type') != 'assistant' or not usage or key in seen:
            continue
        seen.add(key)
        read += usage.get('cache_read_input_tokens', 0)
        out += usage.get('output_tokens', 0)
    return len(seen), read, out


def tokens_read(usage):
    """The context of a request: what it read, cached or not."""
    return sum(usage.get(key) or 0 for key in
               ('input_tokens', 'cache_read_input_tokens', 'cache_creation_input_tokens'))


def context_of(session):
    """The tokens that a session's last turn read, by its id: 0 if it isn't known (land.py)."""
    path = next((p for p in transcripts() if session and os.path.basename(p) == f'{session}.jsonl'), None)
    last = 0
    for line in open(path, errors='replace') if path else ():
        if '"usage"' not in line and '"compact_boundary"' not in line:
            continue
        try:
            record = json.loads(line)
        except ValueError:      # the line being written
            continue
        if record.get('subtype') == 'compact_boundary':
            last = 0
        usage = (record.get('message') or {}).get('usage')
        if record.get('type') == 'assistant' and usage and not record.get('isSidechain'):
            last = tokens_read(usage) or last
    return last


def parse(path):
    s = dict(id=os.path.basename(path)[:-6], path=path, start=None, end=None, title='',
             prompts=[], turns=0, cache_read=0, out=0, peak=0, compactions=0, ci_runs=0,
             ci_lines=[], errors=0, guard=0, denied=0, interrupts=0, error_kinds=None,
             repeats=[], big=[], friction=[], result='', branch='', subagents=(0, 0, 0))
    branches = collections.Counter()
    tools, seen_requests = {}, set()
    commands = collections.Counter()
    error_kinds = collections.Counter()
    ci_calls = 0
    runs = {}           # ci.py's run number: [ci, board or other, failed jobs, first error, passed, job lines]
    prompt = None       # [time, text, turns, cache read] of the prompt being answered

    def job_lines(text):
        return re.findall(r'^\s+(ok|FAILED)\s{2,}(.+)$', text, re.M)

    def scan_ci(text):
        # ci.py prints "pushed ... to wip/... (or board/...)", "run N on BRANCH: URL", a line per
        # job and "== job: step" then the first error of each failed one. Its output can be read
        # more than once (a background task's file), so each run counts once. ci.py pushes to wip/
        # and board/ alone: a run on another branch is one it followed (other).
        starts = [m for m in re.finditer(r'^run (\d+)(?: on (\S+))?: \S+/actions/runs/\d+', text,
                                         re.M)]
        for i, found in enumerate(starts):
            block = text[found.start():starts[i + 1].start() if i + 1 < len(starts) else None]
            before = text[max(0, found.start() - 400):found.start()]
            on = found.group(2) or ('board/' if 'to board/' in before else 'wip/')
            kind = 'board' if on.startswith('board/') else 'ci' if on.startswith('wip/') else 'other'
            run = runs.setdefault(found.group(1), [kind, set(), '', False, set()])
            run[4].update(job_lines(block))
            run[1].update(one_line(j, 90) for j in re.findall(r'^\s*FAILED\s+(.+)$', block, re.M))
            error = re.search(r'^== .*\n(.+)', block, re.M)
            if error and not run[2]:
                run[2] = one_line(error.group(1), 110)
            run[3] = run[3] or 'all passed' in block
        jobs = job_lines(text)
        ci_jobs = ('macos', 'linux', 'windows', 'coverage', 'board')
        if jobs and not starts and any(job.startswith(ci_jobs) for _, job in jobs):
            # Output filtered through grep or tail, without its header: one run, keyed by its
            # job lines (their timings differ from run to run). tools/precommit.sh prints job
            # lines too, but only regression, desktop and esp32.
            # ci.py's last lines name a failed run ("failed in run N:"): that run, so that it
            # counts once with its header's output.
            board = all(job.startswith('board') for _, job in jobs)
            named = re.search(r'^failed in run (\d+):', text, re.M)
            run = runs.setdefault(named.group(1) if named else '~' + str(hash(tuple(jobs))),
                                  ['board' if board else 'ci', set(), '', False, set()])
            run[4].update(jobs)
            run[1].update(one_line(j, 90) for s_, j in jobs if s_ == 'FAILED')
            run[3] = run[3] or 'all passed' in text

    for line in open(path, errors='replace'):
        try:
            record = json.loads(line)
        except ValueError:
            continue
        # A session forked from another (a branch of a conversation) starts with a copy of the
        # other's records, under the other's sessionId: they are counted there.
        if record.get('sessionId', s['id']) != s['id']:
            continue
        kind = record.get('type')
        stamp = record.get('timestamp')
        if stamp:
            s['start'] = s['start'] or stamp
            s['end'] = stamp
        if record.get('gitBranch'):
            branches[record['gitBranch']] += 1
        if kind == 'ai-title':
            s['title'] = record.get('aiTitle', s['title'])
        if kind == 'system' and record.get('subtype') == 'compact_boundary':
            s['compactions'] += 1
        message = record.get('message') or {}
        content = message.get('content')

        if kind == 'assistant':
            key = record.get('requestId') or message.get('id')
            usage = message.get('usage')
            if usage and key not in seen_requests:
                seen_requests.add(key)
                context = tokens_read(usage)
                s['turns'] += 1
                s['cache_read'] += usage.get('cache_read_input_tokens', 0)
                s['out'] += usage.get('output_tokens', 0)
                s['peak'] = max(s['peak'], context)
                if prompt:
                    prompt[2] += 1
                    prompt[3] += usage.get('cache_read_input_tokens', 0)
            for block in content if isinstance(content, list) else []:
                if block.get('type') == 'tool_use':
                    tool_input = block.get('input') or {}
                    repeated = block['id'] in tools     # a record written again
                    tools[block['id']] = (block['name'], tool_input)
                    if block['name'] == 'Bash' and not repeated:
                        command = tool_input.get('command', '')
                        commands[' '.join(command.split())] += 1
                        if re.search(CI_BUILD, command):
                            ci_calls += 1
                elif block.get('type') == 'text':
                    for text_line in block['text'].splitlines():
                        found = re.match(FINAL_LINE, text_line, re.I)
                        if found and found.group(1).lower() == 'friction':
                            s['friction'].append(one_line(found.group(2), 200))
                        elif found:
                            s['result'] = one_line(found.group(1) + ': ' + found.group(2), 200)

        elif kind == 'user':
            if isinstance(content, list) and any(b.get('type') == 'tool_result' for b in content):
                for block in content:
                    if block.get('type') != 'tool_result':
                        continue
                    name, tool_input = tools.get(block.get('tool_use_id'), ('?', {}))
                    text = text_of(block.get('content'))
                    s['big'].append((len(text), describe(name, tool_input)))
                    if '.jsonl' not in json.dumps(tool_input):  # not another session's CI
                        scan_ci(text)
                    if not block.get('is_error'):
                        continue
                    s['errors'] += 1
                    if any(g in text for g in GUARD):
                        s['guard'] += 1
                        label = 'guard'
                    elif any(d in text for d in DENIED):
                        s['denied'] += 1
                        label = 'denied'
                    else:
                        label = name
                    first = one_line(re.sub(r'/\S+', '…', text), 110)
                    error_kinds[f'{label}: {first}'] += 1
                continue
            text = text_of(content)
            if INTERRUPTED in text:
                s['interrupts'] += 1
                continue
            command = re.search(r'<command-name>(.*?)</command-name>', text)
            if command:     # a slash command the user typed
                given = re.search(r'<command-args>(.*?)</command-args>', text, re.S)
                text = command.group(1) + (' ' + given.group(1) if given else '')
            typed = text.strip() and not record.get('isMeta') and \
                (not text.lstrip().startswith('<') or text.lstrip().startswith('<pasted'))
            if typed:
                prompt = [stamp, text, 0, 0]
                s['prompts'].append(prompt)

    # Output read without its header (keyed ~), in part or while the run went on, is of a run read
    # elsewhere when they share a job line, whole or cut short (cut -c), and no job of both has
    # only other lines there (another runner or time): it counts once, with that run.
    def same_run(jobs, others):
        shared = 0
        for word, job in jobs:
            name = job.split(' on ')[0]
            lines = [(w, line) for w, line in others if line.split(' on ')[0] == name]
            found = any(w == word and (line.startswith(job) or job.startswith(line)) for w, line in lines)
            if lines and not found:
                return False
            shared += found
        return shared > 0

    for number in [n for n in runs if n.startswith('~')]:
        kind, failed, error, passed, jobs = runs[number]
        whole = next((run for n, run in runs.items()
                      if n != number and run[0] == kind and same_run(jobs, run[4])), None)
        if whole:
            whole[1] = whole[1] or failed
            whole[2] = whole[2] or error
            whole[3] = whole[3] or passed
            whole[4] |= jobs
            del runs[number]

    # A run with failed jobs that then passed had them run again by ci.py (the CI's failure).
    for number, (kind, failed, error, passed, _) in runs.items():
        status = ('ok' if not failed else 'ok, rerun: ' + '; '.join(sorted(failed))) if passed else \
            ('FAILED ' + '; '.join(sorted(failed)) if failed else '?')
        number = number if number.isdigit() else '-'
        s['ci_lines'].append(f'{number:>5} {kind:5} {status}' +
                             (f' | {error}' if failed and error else ''))
    builds = [run for run in runs.values() if run[0] == 'ci']
    s['ci_runs'] = max(len(builds), ci_calls)
    s['board_runs'] = sum(1 for run in runs.values() if run[0] == 'board')
    s['ci_failed'] = sum(1 for run in builds if run[1] and not run[3])
    s['branch'] = next((b for b, _ in branches.most_common() if b not in ('HEAD',)), '')
    s['error_kinds'] = error_kinds.most_common()
    s['repeats'] = [(n, c) for c, n in commands.most_common(5) if n >= REPEAT_MIN]
    s['big'] = sorted(s['big'], reverse=True)[:4]
    agents = glob.glob(os.path.join(path[:-6], 'subagents', '*.jsonl'))
    if agents:
        totals = [usage_of(a) for a in agents]
        s['subagents'] = (len(agents), sum(t[1] for t in totals), sum(t[2] for t in totals))
    s['flags'] = [name for name, rule in FLAG_RULES if s['turns'] >= MIN_TURNS and rule(s)]
    return s


def k(n):
    return f'{n / 1e6:.1f}M' if n >= 1e6 else f'{n / 1e3:.0f}k' if n >= 1e3 else str(n)


def digest(s):
    if not s['start']:
        print(f"== {s['id'][:8]}  (empty)")
        return
    start, end = when(s['start']), when(s['end'])
    hours, minutes = divmod(int((end - start).total_seconds()) // 60, 60)
    print(f"== {s['id'][:8]}  {start:%m-%d %H:%M}–{end:%H:%M} ({hours}h{minutes:02d})  "
          f"{s['branch']}  {s['title']}")
    print(f"   {s['turns']} turns, {k(s['cache_read'])} cache read, {k(s['out'])} out, "
          f"peak context {k(s['peak'])}, {s['compactions']} compactions", end='')
    count, read, out = s['subagents']
    print(f'; {count} subagents ({k(read)} read, {k(out)} out)' if count else '')
    if s['flags']:
        print('   flags: ' + ' '.join(s['flags']))
    print('   prompts (time, then turns and cache read until the next prompt):')
    for stamp, text, turns, read in s['prompts']:
        print(f'     {when(stamp):%H:%M} {turns:4} {k(read):>6}  {one_line(text, 150)}')
    if s['ci_lines']:
        print(f"   ci.py: {s['ci_runs']} builds, {s['ci_failed']} failed; "
              f"{s['board_runs']} board runs")
        for line in s['ci_lines'][:16]:
            print(f'     {line}')
    if s['errors']:
        print(f"   tool errors: {s['errors']} ({s['guard']} guard, {s['denied']} denied), "
              f"{s['interrupts']} interrupts")
        for kind, n in s['error_kinds'][:10]:
            print(f'     {n}× {kind}')
    for n, command in s['repeats']:
        print(f'   repeated {n}×: {one_line(command, 120)}')
    if s['big']:
        print('   largest results: ' + '; '.join(f'{k(size // 4)} tok {what}'
                                                  for size, what in s['big'][:3]))
    for line in s['friction']:
        print(f'   friction: {line}')
    if s['result']:
        print(f"   {s['result']}")


def turns(path, pattern, width, results):
    """Prints a session's prompts, messages and tool calls, those that match pattern."""
    session = os.path.basename(path)[:-6]
    turn, seen, wanted = 0, set(), set()

    def show(stamp, context, text):
        if pattern and not pattern.search(text):
            return False
        print(f'{turn:4} {when(stamp):%m-%d %H:%M} {k(context) if context else "":>5} {one_line(text, width)}')
        return True

    for line in open(path, errors='replace'):
        try:
            record = json.loads(line)
        except ValueError:
            continue
        stamp, message = record.get('timestamp'), record.get('message') or {}
        # As in parse: a forked session's copy of the other's records isn't its own.
        if not stamp or record.get('isSidechain') or record.get('sessionId', session) != session:
            continue
        content = message.get('content')
        blocks = content if isinstance(content, list) else [{'type': 'text', 'text': content}] if content else []
        if record.get('type') == 'assistant':
            usage = message.get('usage') or {}
            context = tokens_read(usage)
            key = record.get('requestId') or message.get('id')
            turn += key not in seen
            seen.add(key)
            for block in blocks:
                if block.get('type') == 'text':
                    show(stamp, context, 'says: ' + block['text'])
                elif block.get('type') == 'tool_use':
                    given = block.get('input') or {}
                    what = given.get('command') or given.get('file_path') or json.dumps(given, ensure_ascii=False)
                    if show(stamp, context, f"{block['name']}: {what}"):
                        wanted.add(block['id'])
        elif record.get('type') == 'user' and not record.get('isMeta'):
            for block in blocks:
                if block.get('type') == 'text':
                    task = re.search(r'^<task-notification>.*<summary>(.*)</summary>', block['text'], re.S)
                    show(stamp, 0, 'task: ' + task.group(1) if task else 'USER: ' + block['text'])
                elif results and block.get('type') == 'tool_result' and block.get('tool_use_id') in wanted:
                    print(text_of(block.get('content'))[:results].rstrip())


def since(text):
    found = re.fullmatch(r'(\d+)([dh])', text)
    if not found:
        raise argparse.ArgumentTypeError('a number of days or hours, such as 7d or 12h')
    n = int(found.group(1))
    delta = datetime.timedelta(days=n) if found.group(2) == 'd' else datetime.timedelta(hours=n)
    return datetime.datetime.now().astimezone() - delta


def read_log():
    path = log_path()
    if not os.path.exists(path):
        return [], None
    entries, mark = {}, None
    for line in open(path):
        entry = json.loads(line)
        if 'mark' in entry:
            mark = entry['mark']
        else:
            # first: when the session was first logged, which a later record keeps.
            entry['first'] = entries[entry['session']]['first'] if entry['session'] in entries \
                else entry['recorded']
            entries[entry['session']] = entry
    return list(entries.values()), mark


def pending_entries():
    """Flagged sessions since the last retro, within PENDING_DAYS: older ones have gone stale.
    A session is new since the retro if it went on after it, or was first logged after it (one
    that ended without SessionEnd and was caught up later); logging it again, as a catch-up does
    when its transcript is touched, doesn't make it new."""
    entries, mark = read_log()
    recent = since(f'{PENDING_DAYS}d')
    return [e for e in entries if e['flags'] and e['end'] and when(e['end']) >= recent and
            (not mark or when(e['end']) > when(mark) or e['first'] > mark)]


def select(args):
    paths = transcripts()
    chosen = []
    for name in args.sessions:
        if os.path.exists(name):
            chosen.append(name)
        else:
            chosen += [p for p in paths if os.path.basename(p).startswith(name)]
    if args.pending or not (args.sessions or args.issue or args.branch or args.since):
        logged = {e['session'] for e in pending_entries()}
        chosen += [p for p in paths if os.path.basename(p)[:-6] in logged]
    if args.since:
        cutoff = args.since.timestamp()
        chosen += [p for p in paths if os.path.getmtime(p) >= cutoff]
    if args.issue or args.branch:
        mention = args.issue and re.compile(rf'#{args.issue}\b|issues\.py \w+ {args.issue}\b')
        for p in paths:
            with open(p, errors='replace') as f:
                text = f.read()
            if (mention and mention.search(text)) or \
                    (args.branch and f'"gitBranch":"{args.branch}"' in text):
                chosen.append(p)
    return list(dict.fromkeys(chosen))


def summary(s):
    return dict(session=s['id'], path=s['path'], start=s['start'], end=s['end'],
                branch=s['branch'], title=s['title'], turns=s['turns'], cache_read=s['cache_read'],
                out=s['out'], peak=s['peak'], compactions=s['compactions'], ci_runs=s['ci_runs'],
                ci_failed=s['ci_failed'], errors=s['errors'], guard=s['guard'], denied=s['denied'],
                interrupts=s['interrupts'], flags=s['flags'], friction=s['friction'],
                recorded=datetime.datetime.now().astimezone().isoformat())


def record(paths, by='catch-up', logged=None):
    """by: the SessionEnd hook's reason, or catch-up for a session recorded at a later start.
    logged: the log's entries by session, of which those unchanged aren't recorded again."""
    with open(log_path(), 'a') as log:
        for path in paths:
            s = parse(path)
            before = (logged or {}).get(s['id'])
            if before and (before['end'], before['turns']) == (s['end'], s['turns']):
                continue
            if s['turns']:
                log.write(json.dumps(dict(summary(s), by=by)) + '\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0],
                                     epilog=__doc__.split('\n', 1)[1],
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest='command', required=True)
    for name in ('digest', 'record'):
        sub = commands.add_parser(name)
        sub.add_argument('sessions', nargs='*')
        sub.add_argument('--since', type=since)
        if name == 'digest':
            sub.add_argument('--issue', type=int)
            sub.add_argument('--branch')
            sub.add_argument('--pending', action='store_true')
    sub = commands.add_parser('turns')
    sub.add_argument('session')
    sub.add_argument('pattern', nargs='?', type=re.compile, metavar='REGEX')
    sub.add_argument('--width', type=int, default=200, help='cut each line to this many characters (200)')
    sub.add_argument('--results', type=int, default=0, metavar='N', help="N characters of each call's result")
    commands.add_parser('pending')
    commands.add_parser('mark')
    commands.add_parser('log').add_argument('--since', type=since, default=since('30d'))
    args = parser.parse_args()

    if args.command == 'record' and not args.sessions and not args.since:
        # The SessionEnd hook: never fail the session's exit over a log line.
        try:
            hook = json.load(sys.stdin)
            record([hook['transcript_path']], 'SessionEnd ' + hook.get('reason', '?'))
        except (Exception, SystemExit) as error:
            print(f'retro.py record: {error}', file=sys.stderr)
        return
    if args.command == 'record':
        args.issue = args.branch = args.pending = None
        paths = select(args)
        record(paths)
        print(f'recorded {len(paths)} sessions in {log_path()}')
    elif args.command == 'digest':
        paths = select(args)
        if not paths:
            print('no sessions match' + ('' if args.sessions or args.issue or args.branch or
                                         args.since else ' (none flagged since the last retro)'))
        sessions = [parse(p) for p in paths]
        for s in sessions:
            digest(s)
        recurring = collections.Counter(kind for s in sessions for kind, _ in s['error_kinds'])
        common = [(kind, n) for kind, n in recurring.most_common(8) if n > 1]
        if common:
            print('== errors in more than one session')
            for kind, n in common:
                print(f'   {n} sessions: {kind}')
    elif args.command == 'turns':
        args.sessions, args.pending, args.issue, args.branch, args.since = [args.session], False, None, None, None
        paths = select(args)
        if len(paths) != 1:
            sys.exit(f'retro.py: {len(paths)} sessions start with {args.session}')
        turns(paths[0], args.pattern, args.width, args.results)
    elif args.command == 'pending':
        # Catch up first with sessions that ended without SessionEnd (a closed terminal, a
        # killed process) or that have gone on since they were recorded.
        entries, _ = read_log()
        logged = {e['session']: e for e in entries}
        recent = since(f'{PENDING_DAYS}d').timestamp()

        def touched(path):
            entry = logged.get(os.path.basename(path)[:-6])
            return entry is None or \
                os.path.getmtime(path) > datetime.datetime.fromisoformat(entry['recorded']).timestamp()
        record([p for p in transcripts() if os.path.getmtime(p) >= recent and touched(p)], logged=logged)
        waiting = pending_entries()
        if waiting:
            flags = collections.Counter(f for e in waiting for f in e['flags'])
            detail = ', '.join(f'{n} {flag}' for flag, n in flags.most_common(4))
            message = f'{len(waiting)} flagged sessions since the last retro ({detail}): /retro'
            print(json.dumps({'systemMessage': message}))
    elif args.command == 'mark':
        with open(log_path(), 'a') as log:
            log.write(json.dumps({'mark': datetime.datetime.now().astimezone().isoformat()}) + '\n')
    elif args.command == 'log':
        entries, mark = read_log()
        for e in sorted(entries, key=lambda e: e['start'] or ''):
            if not e['start'] or when(e['start']) < args.since:
                continue
            print(f"{when(e['start']):%m-%d %H:%M} {e['session'][:8]} {e['branch'][:22]:22} "
                  f"{e['turns']:4} turns {k(e['cache_read']):>6} read {k(e['peak']):>5} peak  "
                  f"ci {e['ci_runs']}/{e['ci_failed']} failed  guard {e['guard']}  "
                  f"{' '.join(e['flags'])}  [{e.get('by', 'record')}]")
        if mark:
            print(f'last retro: {when(mark):%m-%d %H:%M}')


if __name__ == '__main__':
    # Each line as it comes, into a pipe or a file too, for whoever follows the output.
    sys.stdout.reconfigure(line_buffering=True)
    try:
        main()
    except BrokenPipeError:     # | head
        os.dup2(os.open(os.devnull, os.O_WRONLY), sys.stdout.fileno())
