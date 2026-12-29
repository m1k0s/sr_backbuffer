#!/usr/bin/env python3
# Starts a task's worktree, and lands its branch on master: merges it in the main checkout,
# pushes master to `local`, and cleans up after it:
#
#   tools/land.py --start TASK                 a worktree for TASK: ../<checkout>_TASK on a new
#                                              branch TASK from master, its commits unsigned
#   tools/land.py BRANCH                       what landing BRANCH would merge, to review: its
#                                              commits and messages, its files, its CI status
#   tools/land.py BRANCH -F FILE               land it: a signed merge commit with FILE's
#                                              message (or -m MESSAGE)
#   tools/land.py BRANCH -F FILE --close N [--comment FILE]
#                                              land it, then close issue N (--close again for
#                                              another)
#   tools/land.py BRANCH -F FILE --keep        land it, keeping its worktree, its branch and its
#                                              CI branches, for more work; runs in the worktree
#                                              too, for a session that can't leave it
#   tools/land.py BRANCH -F FILE --no-ci       land it without a passing CI run: only when the
#                                              user says so
#   tools/land.py BRANCH --drop                clean up without landing: a prototype not kept
#   tools/land.py --sync                       in a worktree: bring master in, keeping what is
#                                              uncommitted, so that its diff shows only this work
#
# --start runs anywhere in the repository. It copies the main checkout's platformio_local.ini
# (gitignored; it pins the boards) into the worktree, and turns commit signing off there alone
# (extensions.worktreeConfig, then commit.gpgsign false in its config.worktree): a branch's
# commits are a work in progress, and master's merge commit is the one signed.
#
# The preview runs anywhere. Landing runs in the main checkout, on master: a session isolated in
# a worktree leaves it first (ExitWorktree), or lands with --keep, which removes nothing. It checks
# before it changes anything: BRANCH's worktree has nothing uncommitted, no commit message (the
# merge's nor BRANCH's) names an issue number, and CI has passed what lands.
#
# What lands is the tree that the merge makes of BRANCH and master as they are, whoever has landed
# since BRANCH was tested. It needs no CI run of its own if it changes nothing that CI reads on
# master, or if a run has passed the same but for what CI doesn't read (tools/ci_inputs.py: notes,
# most tools and most comments). So a branch of notes lands as it is, and a tested one lands without
# a sync on a master that has only gained notes. Otherwise it says whether to --sync first. It
# goes by the ci_inputs.py that would land: a branch may change that, and its run was recorded by its own.
#
# In a Claude Code session whose context has grown long, the preview says how long, as every turn of
# landing reads it all again.
#
# Gitea's master gains commits by itself: GitHub's (.github/workflows/follow_github.yml). Landing and
# --sync first fast-forward the main checkout's master to it, as the push would be refused with the
# merge already made; the preview, which changes nothing, says when it has commits that master lacks.
#
# Nothing in the main checkout may be in the merge's way: an untracked or ignored file where BRANCH
# adds one, or an uncommitted change to a file BRANCH changes. Nor may anything be staged there: git
# then refuses any merge.
#
# Then it merges, always as a merge commit, signed, so it waits for Touch ID; pushes master to
# `local`; deletes the checkout's CI branches there that exist (wip/<checkout> and
# board/<env>/<checkout>, as tools/ci.py names them); removes the worktree and deletes the branch.
# Pushing to GitHub stays with the user. Last, it names the run that the push started on master, if
# Gitea answers within a minute.
#
# --close closes the issue once master is pushed, through tools/issues.py, with the comment "Done in
# <merge commit>." and FILE's text after it; an issue that can't be read stops the landing before it
# starts, and one that then fails to close doesn't undo it (exit status 1, at the end). --drop merges
# and pushes nothing: it cleans up the same way, and prints the commit BRANCH was at, which `git
# branch BRANCH <commit>` brings back until git collects it. Commit what is worth keeping first: it
# refuses a worktree with changes, as landing does.
#
# --sync runs in the worktree, on its branch. It sets what is uncommitted aside (untracked files
# too) as a stash commit kept under refs/sync/<branch>, not in the stash every worktree shares,
# fast-forwards the branch to master (or merges master in, if the branch has commits of its own),
# then puts the work back. CHANGELOG.md merges by union (.gitattributes), so two branches'
# Unreleased lines don't conflict. Conflicts anywhere else are listed and left marked in the
# files, the merge in progress to finish; the uncommitted work then waits under refs/sync/<branch>
# for `git stash apply refs/sync/<branch>` once the merge is committed.
import argparse, os, re, shutil, subprocess, sys, types
import ci_inputs, debian, retro

# Each line as it comes, into a pipe or a file too, for whoever follows the output.
sys.stdout.reconfigure(line_buffering=True)

# Issue numbers in a commit message: `#12`, `issue 12`, `issues 12, 34`. The issues get new
# numbers when they move to GitHub, so a message names none.
ISSUE_NUMBER = re.compile(r'#\d+|\bissues?\s+\d+(?:\s*(?:,|and)\s*\d+)*', re.IGNORECASE)

LONG_CONTEXT = 200_000      # tokens past which the preview says to suggest /compact


def git(*args, cwd=None, check=True):
    result = subprocess.run(['git'] + list(args), cwd=cwd, capture_output=True, text=True)
    if check and result.returncode != 0:
        sys.exit(f"land.py: git {' '.join(args)} failed:\n{(result.stderr or result.stdout).strip()}")
    return result.stdout.strip() if check else result


def step(text):
    print(text, flush=True)


def issue_numbers(branch):
    """The branch's commits whose messages name an issue number, one line each."""
    found = []
    for commit in git('log', '--format=%h%x00%B%x01', f'master..{branch}').split('\x01'):
        if commit.strip():
            short, body = commit.strip().split('\x00', 1)
            found += [f'{short}: {match}' for match in ISSUE_NUMBER.findall(body)]
    return found


parser = argparse.ArgumentParser(allow_abbrev=False)
parser.add_argument('branch', nargs='?')
parser.add_argument('-m', dest='message', help='the merge commit\'s message')
parser.add_argument('-F', dest='file', help='a file holding the merge commit\'s message')
parser.add_argument('--keep', action='store_true', help='keep the worktree, the branch and its CI branches')
parser.add_argument('--drop', action='store_true', help='clean up without merging or pushing')
parser.add_argument('--no-ci', action='store_true', help='land without a passing CI run (only when the user says so)')
parser.add_argument('--sync', action='store_true', help='in a worktree: bring master in, keeping uncommitted work')
parser.add_argument('--close', metavar='N', type=int, action='append', default=[],
                    help='close issue N once landed, naming the merge commit')
parser.add_argument('--comment', metavar='FILE', help='with one --close, text to add to its comment')
parser.add_argument('--start', metavar='TASK', help='a worktree of its own for TASK, on a new branch from master')
args = parser.parse_args()
if (args.close or args.comment) and not (args.branch and (args.message or args.file)):
    parser.error('--close and --comment go with landing a branch (-F or -m)')
if args.comment and len(args.close) != 1:
    parser.error('--comment goes with one --close')
if args.start and (args.branch or args.sync or args.drop or args.keep or args.message or args.file or args.no_ci):
    parser.error('--start takes only the task\'s name')
if args.sync and (args.drop or args.keep or args.message or args.file or args.no_ci):
    parser.error('--sync takes no --drop, --keep, --no-ci, -m or -F')
if not args.sync and not args.start and not args.branch:
    parser.error('give the branch to land')

common = git('rev-parse', '--path-format=absolute', '--git-common-dir')
main = os.path.dirname(common)    # the main checkout


def start(task):
    path = os.path.join(os.path.dirname(main), f'{os.path.basename(main)}_{task}')
    if os.path.exists(path):
        sys.exit(f'land.py: {path} exists already')
    if git('rev-parse', '--verify', '-q', f'refs/heads/{task}', check=False).returncode == 0:
        sys.exit(f'land.py: a branch {task} exists already')
    git('worktree', 'add', '-q', '-b', task, path, 'master', cwd=main)
    local = os.path.join(main, 'platformio_local.ini')
    if os.path.exists(local):
        shutil.copy2(local, path)
    if git('config', '--get', 'extensions.worktreeConfig', cwd=main, check=False).stdout.strip() != 'true':
        git('config', 'extensions.worktreeConfig', 'true', cwd=main)
    git('config', '--worktree', 'commit.gpgsign', 'false', cwd=path)
    step(f'{path}: branch {task} from master at {git("rev-parse", "--short", "master")}, commits unsigned'
         + (', platformio_local.ini copied' if os.path.exists(local) else ''))


def catch_up(change=True):
    # Fast-forwards the main checkout's master to Gitea's, or exits saying why it can't. With change
    # False, exits if there is anything to bring in.
    debian.reach('land.py')
    git('fetch', '-q', 'local', 'master', cwd=main)
    lacks = git('rev-list', '--count', 'master..local/master', cwd=main)
    if lacks == '0':
        return
    if git('rev-list', '--count', 'local/master..master', cwd=main) != '0':
        sys.exit("land.py: master and Gitea's have both moved: the user merges local/master into it in the main checkout")
    if not change:
        sys.exit(f"land.py: Gitea's master has {lacks} commits that master lacks, from GitHub, which what follows "
                 "leaves out: tools/land.py --sync in the branch's worktree brings them in")
    if git('branch', '--show-current', cwd=main) != 'master':
        sys.exit(f"land.py: Gitea's master has {lacks} commits that master lacks, but the main checkout is not on master")
    # Refused if an uncommitted, untracked or ignored file is in the way.
    git('merge', '--ff-only', '--no-overwrite-ignore', '-q', 'local/master', cwd=main)
    step(f"master fast-forwarded to Gitea's, {lacks} commits: {git('log', '--oneline', '-1', 'master', cwd=main)}")


def try_catch_up(change=True):
    # For what can go on with master as it is.
    try:
        catch_up(change)
    except SystemExit as problem:
        step(str(problem))


def sync():
    here = git('rev-parse', '--show-toplevel')
    branch = git('branch', '--show-current', cwd=here)
    if args.branch and args.branch != branch:
        sys.exit(f'land.py: --sync runs in {args.branch}\'s worktree, not on {branch or "a detached HEAD"}')
    if git('rev-parse', '--path-format=absolute', '--git-dir', cwd=here) == common:
        sys.exit('land.py: --sync runs in a worktree, not the main checkout')
    try_catch_up()
    if git('merge-base', '--is-ancestor', 'master', 'HEAD', cwd=here, check=False).returncode == 0:
        step(f'{branch} already has everything on master')
        return
    saved = None
    if git('status', '--porcelain', cwd=here):
        # Staging everything first puts untracked files in the stash commit too.
        git('add', '-A', cwd=here)
        saved = git('stash', 'create', 'land.py --sync', cwd=here)
        git('update-ref', '-m', 'land.py --sync', f'refs/sync/{branch}', saved, cwd=here)
        git('reset', '--hard', '-q', cwd=here)
        step(f'uncommitted work set aside as refs/sync/{branch}')
    ahead = git('rev-list', '--count', 'master..HEAD', cwd=here)
    failed = False
    if ahead == '0':
        git('merge', '--ff-only', '-q', 'master', cwd=here)
        step(f'{branch} fast-forwarded to master: {git("log", "--oneline", "-1", cwd=here)}')
    else:
        signed = git('config', '--get', 'commit.gpgsign', cwd=here, check=False).stdout.strip() == 'true'
        step(f'{branch} has {ahead} commits of its own, so master comes in as a merge commit'
             + (' (signed: Touch ID)' if signed else ''))
        merged = git('merge', '--no-ff', '-q', '-m', f'Merge master into {branch}', 'master', cwd=here, check=False)
        if merged.returncode != 0:
            conflicts = git('diff', '--name-only', '--diff-filter=U', cwd=here)
            if not conflicts:
                git('merge', '--abort', cwd=here, check=False)
                step(f'merging master failed, and was aborted:\n{(merged.stdout + merged.stderr).strip()}')
                failed = True
            else:
                # The merge stays in progress with its conflicts marked, to finish rather than redo.
                # The set-aside work can't go back onto a half-merged tree, so it waits.
                back = f'; then git stash apply refs/sync/{branch} puts the uncommitted work back' if saved else ''
                sys.exit(f'land.py: merging master left conflicts to resolve in:\n{conflicts}\n'
                         f'Resolve them, git add them, then git commit --no-edit{back}. '
                         f'git merge --abort backs out instead.')
    if saved:
        applied = git('stash', 'apply', '-q', saved, cwd=here, check=False)
        conflicts = git('diff', '--name-only', '--diff-filter=U', cwd=here)
        git('reset', '-q', cwd=here, check=False)   # unstaged, as it was
        if applied.returncode != 0:
            sys.exit(f'land.py: putting the work back left conflicts to resolve in:\n'
                     f'{conflicts or applied.stderr.strip()}\n'
                     f'(git stash apply refs/sync/{branch} on a clean tree brings it back as it was)')
        step('uncommitted work put back')
    if failed:
        sys.exit(1)


def changed_files(branch, *options):
    # What the merge brings to master, with both of a rename's paths.
    return git('-c', 'core.quotePath=false', 'diff', '--no-renames', '--name-only', *options,
               f'master...{branch}', cwd=main).splitlines()


def in_the_way(branch):
    # The main checkout's files that the merge would overwrite: git refuses to, but for ignored
    # ones, which it replaces without a word.
    added = changed_files(branch, '--diff-filter=A')
    found = git('--literal-pathspecs', '-c', 'core.quotePath=false', 'ls-files', '--others', '--', *added,
                cwd=main).splitlines() if added else []
    edited = git('-c', 'core.quotePath=false', 'diff', '--no-renames', '--name-only', 'HEAD', cwd=main).splitlines()
    # Git refuses to merge with anything staged, whichever files the merge changes.
    staged = git('-c', 'core.quotePath=false', 'diff', '--cached', '--no-renames', '--name-only', cwd=main).splitlines()
    return [f'{f} (not in git)' for f in found] + \
        [f'{f} (staged)' for f in staged] + \
        [f'{f} (uncommitted changes)' for f in sorted(set(edited) & set(changed_files(branch)) - set(staged))]


def issues(*arguments, text=None):
    return subprocess.run([sys.executable, os.path.join(main, 'tools', 'issues.py'), *arguments], cwd=main,
                          input=text, capture_output=True, text=True)


def ci_rules(tree):
    # The tree's own tools/ci_inputs.py, as a module.
    source = git('show', f'{tree}:tools/ci_inputs.py', cwd=main)
    rules = types.ModuleType('ci_inputs')
    rules.__file__ = ci_inputs.__file__
    exec(compile(source, f'{tree[:12]}:tools/ci_inputs.py', 'exec'), rules.__dict__)
    return rules


def ci_status(branch):
    # Whether BRANCH may land as far as CI goes: (True or False, a line saying why). It judges the
    # tree that the merge will make, which git merge-tree writes without touching a checkout.
    merged = git('merge-tree', '--write-tree', '--name-only', '--no-messages', 'master', branch, cwd=main, check=False)
    if merged.returncode == 1:
        return False, ('CI: merging it into master conflicts, so tools/land.py --sync in its worktree first: '
                       + ci_inputs.named(merged.stdout.splitlines()[1:]))
    if merged.returncode != 0:
        sys.exit(f'land.py: git merge-tree failed:\n{merged.stderr.strip()}')
    tree = merged.stdout.strip()
    rules = ci_rules(tree)
    changed = rules.changed('master', tree)
    if not changed:
        return True, 'CI: not needed, as it changes nothing that CI reads'
    run, exact = rules.passed_run(tree)
    if run:
        return True, f"CI: what lands passed in {run}" + ('' if exact else ', but for what CI doesn\'t read')
    gained = rules.changed(git('merge-base', 'master', branch, cwd=main), 'master')
    if gained:
        return False, (f'CI: master has changed what CI reads ({rules.named(gained)}) since the branch last had it: '
                       'tools/land.py --sync in its worktree, then tools/ci.py there')
    return False, (f'CI: what lands has not passed, and changes what CI reads ({rules.named(changed)}): '
                   'tools/ci.py in its worktree, with everything committed, runs it')


if args.start:
    start(args.start)
    sys.exit(0)
if args.sync:
    sync()
    sys.exit(0)
if args.drop and (args.keep or args.message or args.file or args.no_ci):
    parser.error('--drop lands nothing: it takes no --keep, --no-ci, -m or -F')

# The main checkout, on master. The preview, without a message, runs anywhere.
repo = main
previewing = not args.drop and not (args.message or args.file)
if not previewing and not args.keep and git('rev-parse', '--path-format=absolute', '--git-dir') != common:
    sys.exit('land.py: run it from the main checkout, not a worktree (ExitWorktree first), or with --keep')
if git('branch', '--show-current', cwd=repo) != 'master':
    sys.exit('land.py: the main checkout is not on master')
if git('rev-parse', '--verify', '-q', f'refs/heads/{args.branch}', cwd=repo, check=False).returncode != 0:
    sys.exit(f'land.py: no branch {args.branch}')
if previewing:
    try_catch_up(change=False)
elif not args.drop:
    catch_up()

# The branch's worktree, if it has one, with nothing uncommitted (ignored files aside).
worktree = None
current = None
for line in git('worktree', 'list', '--porcelain', cwd=repo).splitlines() + ['']:
    if line.startswith('worktree '):
        current = line[len('worktree '):]
    elif line == f'branch refs/heads/{args.branch}':
        worktree = current
if worktree and os.path.realpath(worktree) == os.path.realpath(repo):
    sys.exit(f'land.py: {args.branch} is the main checkout\'s branch')
uncommitted = git('status', '--short', cwd=worktree) if worktree else ''

ahead = git('rev-list', '--count', f'master..{args.branch}', cwd=repo)
behind = git('rev-list', '--count', f'{args.branch}..master', cwd=repo)
tip = git('rev-parse', args.branch, cwd=repo)
landing_on = git('rev-parse', 'master', cwd=repo)

# Without a message: what landing would merge, for the user to review.
if previewing:
    if ahead == '0':
        step(f'{args.branch} has nothing master lacks')
        sys.exit(0)
    passed, why = ci_status(args.branch)
    step(f'{args.branch}: {ahead} commits master lacks' +
         (f'; master has {behind} it lacks, which the merge brings together' if behind != '0' else ''))
    step(why)
    context = retro.context_of(os.environ.get('CLAUDE_CODE_SESSION_ID'))
    if context > LONG_CONTEXT:
        step(f"context: {context // 1000}k tokens in this session, which each turn of landing reads again: "
             "in the message that asks for the user's OK, suggest that they run /compact first (/land, step 6)")
    if uncommitted:
        step(f'uncommitted in {worktree}, which landing refuses:\n{uncommitted}')
    step('\n' + git('log', '--reverse', '--format=--- %h %s%n%n%b', f'master..{args.branch}', cwd=repo))
    step(git('diff', '--stat', f'master...{args.branch}', cwd=repo))
    numbered = issue_numbers(args.branch)
    if numbered:
        step('\nissue numbers in its commit messages, which landing refuses:\n  ' + '\n  '.join(numbered))
    blocking = in_the_way(args.branch)
    if blocking:
        step(f'\nin the way in {main}, which landing refuses:\n  ' + '\n  '.join(blocking))
    step(f'\nto land it, with a merge message the user has approved: tools/land.py {args.branch} -F FILE [--close N]')
    sys.exit(0)

if uncommitted:
    sys.exit(f'land.py: {worktree} has uncommitted changes:\n{uncommitted}')
if not args.drop and ahead != '0':
    if args.file:
        with open(args.file, encoding='utf-8') as f:
            args.message = f.read()
    numbered = [f'merge message: {match}' for match in ISSUE_NUMBER.findall(args.message)] + issue_numbers(args.branch)
    if numbered:
        sys.exit('land.py: commit messages name issues by number, and the numbers change when the issues '
                 'move to GitHub: say what changed instead\n  ' + '\n  '.join(numbered))
    passed, why = ci_status(args.branch)
    if not passed and not args.no_ci:
        sys.exit(f'land.py: {why} (or --no-ci, when the user says so)')
    step(why if passed else 'CI: skipped (--no-ci)')
    blocking = in_the_way(args.branch)
    if blocking:
        sys.exit(f'land.py: in the way in {main}: see whose they are before moving them\n  ' + '\n  '.join(blocking))
    comment = ''
    if args.comment:
        with open(args.comment, encoding='utf-8') as f:
            comment = f.read().strip()
    for number in args.close:
        shown = issues('show', str(number))
        if shown.returncode != 0:
            sys.exit(f'land.py: nothing landed, as issue {number} can\'t be read:\n{shown.stderr.strip()}')
elif args.close:
    sys.exit(f'land.py: {args.branch} has nothing master lacks: close the issue with tools/issues.py')


def finish():
    # Last, so that a Gitea that is slow to answer holds nothing up.
    if ahead != '0':
        try:
            asked = subprocess.run([sys.executable, os.path.join(main, 'tools', 'ci.py'), '--started', landed], cwd=main,
                                   capture_output=True, text=True, timeout=60)
            found, problem = asked.stdout.strip(), asked.stderr.strip()
        except subprocess.TimeoutExpired:
            found, problem = '', 'no answer from Gitea in a minute'
        step(f"{found} (tools/ci.py --run {found.split()[1]} follows it)" if found else f"master's run is not known: {problem}")
    sys.exit(1 if unclosed else 0)


debian.reach('land.py')  # before anything changes, as it pushes to `local`
if not args.drop and git('rev-parse', 'master', cwd=repo) != landing_on:
    sys.exit('land.py: nothing landed, as master moved while this checked what lands: run it again')

# A merge commit, signed, with the message given.
if args.drop:
    step(f'dropping {args.branch} at {tip[:12]}, with {ahead} commits master lacks')
    ahead = '0'
elif ahead == '0':
    step(f'{args.branch} has nothing master lacks')
else:
    merged = git('merge', '--no-ff', '-q', args.branch, '-m', args.message, cwd=repo, check=False)
    if merged.returncode != 0:
        git('merge', '--abort', cwd=repo, check=False)
        sys.exit(f'land.py: merging {args.branch} failed, and was aborted:\n{(merged.stdout + merged.stderr).strip()}')
    step(f'{args.branch} merged into master: {git("log", "--oneline", "-1", cwd=repo)}')

if ahead != '0':
    git('push', '-q', 'local', 'master', cwd=repo)
    landed = git('rev-parse', 'master', cwd=repo)
    step(f'master pushed to local at {git("rev-parse", "--short", "master", cwd=repo)}')

unclosed = []
for number in args.close:
    done = f'Done in {git("rev-parse", "--short=8", "master", cwd=repo)}.' + (f'\n\n{comment}' if comment else '')
    closed = issues('close', str(number), text=done)
    step(f'closed: {closed.stdout.strip()}' if closed.returncode == 0 else
         f'issue {number} is NOT closed, though the branch landed: {closed.stderr.strip()}')
    if closed.returncode != 0:
        unclosed.append(number)

if args.keep:
    finish()

# The checkout's CI branches on local: ci.py names them after the checkout's folder.
checkout = os.path.basename(worktree) if worktree else None
if checkout:
    heads = [line.split('refs/heads/', 1)[1] for line in git('ls-remote', '--heads', 'local', cwd=repo).splitlines()]
    ours = [h for h in heads if h == f'wip/{checkout}' or (h.startswith('board/') and h.endswith(f'/{checkout}'))]
    if ours:
        git('push', '-q', 'local', '--delete', *ours, cwd=repo)
        step(f"deleted on local: {', '.join(ours)}")
    git('worktree', 'remove', worktree, cwd=repo)
    step(f'removed the worktree {worktree}')
git('branch', '-D' if args.drop else '-d', args.branch, cwd=repo)
step(f'deleted the branch {args.branch}' + (f' (git branch {args.branch} {tip[:12]} brings it back)' if args.drop else ''))
finish()
