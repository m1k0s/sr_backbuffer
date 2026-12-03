#!/usr/bin/env python3
# Lands a worktree's branch on master: merges it in the main checkout, pushes master to `local`,
# and cleans up after it:
#
#   tools/land.py BRANCH                       fast-forward master to BRANCH
#   tools/land.py BRANCH -F FILE               a merge commit, with FILE's message, when master
#                                              has moved on (or -m MESSAGE)
#   tools/land.py BRANCH --keep                keep BRANCH's worktree, its branch and its CI
#                                              branches, for more work
#   tools/land.py BRANCH --drop                clean up without landing: a prototype not kept
#
# Runs in the main checkout, on master: a session isolated in a worktree leaves it first
# (ExitWorktree). It checks before it changes anything: BRANCH's worktree has nothing
# uncommitted, and master can fast-forward or a message is given. Then it merges, pushes master
# to `local`, deletes the checkout's CI branches there that exist (wip/<checkout> and
# board/<env>/<checkout>, as tools/ci.py names them), removes the worktree and deletes the branch.
# A merge commit is signed, so it waits for Touch ID. Pushing to GitHub stays with the user.
# --drop merges and pushes nothing: it cleans up the same way, and prints the commit BRANCH was
# at, which `git branch BRANCH <commit>` brings back until git collects it. Commit what is worth
# keeping first: it refuses a worktree with changes, as landing does.
import argparse, os, subprocess, sys


def git(*args, cwd=None, check=True):
    result = subprocess.run(['git'] + list(args), cwd=cwd, capture_output=True, text=True)
    if check and result.returncode != 0:
        sys.exit(f"land.py: git {' '.join(args)} failed:\n{(result.stderr or result.stdout).strip()}")
    return result.stdout.strip() if check else result


def step(text):
    print(text, flush=True)


parser = argparse.ArgumentParser(allow_abbrev=False)
parser.add_argument('branch')
parser.add_argument('-m', dest='message', help='the merge commit\'s message, if it takes one')
parser.add_argument('-F', dest='file', help='a file holding the merge commit\'s message')
parser.add_argument('--keep', action='store_true', help='keep the worktree, the branch and its CI branches')
parser.add_argument('--drop', action='store_true', help='clean up without merging or pushing')
args = parser.parse_args()
if args.drop and (args.keep or args.message or args.file):
    parser.error('--drop lands nothing: it takes no --keep, -m or -F')

# The main checkout, on master.
repo = git('rev-parse', '--show-toplevel')
if git('rev-parse', '--path-format=absolute', '--git-dir', cwd=repo) != \
        git('rev-parse', '--path-format=absolute', '--git-common-dir', cwd=repo):
    sys.exit('land.py: run it from the main checkout, not a worktree (ExitWorktree first)')
if git('branch', '--show-current', cwd=repo) != 'master':
    sys.exit('land.py: the main checkout is not on master')
if git('rev-parse', '--verify', '-q', f'refs/heads/{args.branch}', cwd=repo, check=False).returncode != 0:
    sys.exit(f'land.py: no branch {args.branch}')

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
if worktree and git('status', '--porcelain', cwd=worktree):
    sys.exit(f'land.py: {worktree} has uncommitted changes:\n{git("status", "--short", cwd=worktree)}')

# A fast-forward, or a merge commit with the message given.
ahead = git('rev-list', '--count', f'master..{args.branch}', cwd=repo)
fast = git('merge-base', '--is-ancestor', 'master', args.branch, cwd=repo, check=False).returncode == 0
tip = git('rev-parse', args.branch, cwd=repo)
if args.drop:
    step(f'dropping {args.branch} at {tip[:12]}, with {ahead} commits master lacks')
    ahead = '0'
elif ahead == '0':
    step(f'{args.branch} has nothing master lacks')
elif not fast and not (args.message or args.file):
    behind = git('log', '--oneline', f'{args.branch}..master', cwd=repo)
    sys.exit(f'land.py: master has moved on, so landing {args.branch} takes a merge commit: give its '
             f'message with -F FILE or -m. master has:\n{behind}')
elif fast:
    git('merge', '--ff-only', '-q', args.branch, cwd=repo)
    step(f'master fast-forwarded to {args.branch}: {git("log", "--oneline", "-1", cwd=repo)}')
else:
    message = ['-F', os.path.abspath(args.file)] if args.file else ['-m', args.message]
    merged = git('merge', '--no-ff', '-q', args.branch, *message, cwd=repo, check=False)
    if merged.returncode != 0:
        git('merge', '--abort', cwd=repo, check=False)
        sys.exit(f'land.py: merging {args.branch} failed, and was aborted:\n{(merged.stdout + merged.stderr).strip()}')
    step(f'{args.branch} merged into master: {git("log", "--oneline", "-1", cwd=repo)}')

if ahead != '0':
    git('push', '-q', 'local', 'master', cwd=repo)
    step(f'master pushed to local at {git("rev-parse", "--short", "master", cwd=repo)}')

if args.keep:
    sys.exit(0)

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
