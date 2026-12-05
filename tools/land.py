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
#   tools/land.py --sync                       in a worktree: bring master in, keeping what is
#                                              uncommitted, so that its diff shows only this work
#
# Runs in the main checkout, on master: a session isolated in a worktree leaves it first
# (ExitWorktree). It checks before it changes anything: BRANCH's worktree has nothing
# uncommitted, and master can fast-forward or a message is given. Then it merges, pushes master
# to `local`, deletes the checkout's CI branches there that exist (wip/<checkout> and
# board/<env>/<checkout>, as tools/ci.py names them), removes the worktree and deletes the branch.
# A merge commit is signed, so it waits for Touch ID. Pushing to GitHub stays with the user.
# After merging it relinks the Unity exporter's sources into the Unity project, as the merge
# breaks the hard links (mesh_3d_unity_exporter/AGENTS.md).
# --drop merges and pushes nothing: it cleans up the same way, and prints the commit BRANCH was
# at, which `git branch BRANCH <commit>` brings back until git collects it. Commit what is worth
# keeping first: it refuses a worktree with changes, as landing does.
#
# --sync runs in the worktree, on its branch. It sets what is uncommitted aside (untracked files
# too) as a stash commit kept under refs/sync/<branch>, not in the stash every worktree shares,
# fast-forwards the branch to master (or merges master in, a signed commit, if the branch has
# commits of its own), then puts the work back. CHANGELOG.md merges by union (.gitattributes), so
# two branches' Unreleased lines don't conflict. Conflicts anywhere else are left marked in the
# files, and `git stash apply refs/sync/<branch>` brings the work back as it was.
import argparse, os, subprocess, sys
import debian


def git(*args, cwd=None, check=True):
    result = subprocess.run(['git'] + list(args), cwd=cwd, capture_output=True, text=True)
    if check and result.returncode != 0:
        sys.exit(f"land.py: git {' '.join(args)} failed:\n{(result.stderr or result.stdout).strip()}")
    return result.stdout.strip() if check else result


def step(text):
    print(text, flush=True)


# The Unity exporter's sources are hard links into the Unity project that exports the meshes
# (mesh_3d_unity_exporter/AGENTS.md). A merge replaces the files it changes, which breaks them.
UNITY_EDITOR = os.path.expanduser('~/Personal-Unity/Crash/Assets/Editor')
EXPORTER = ['MeshExporter.cs', 'TriangleStripper.cs']


def relink_exporter(repo, before):
    """Relinks each exporter source the merge unlinked from the Unity project's copy, when that
    copy holds master's version from before the merge or after it; else says to compare them."""
    for name in EXPORTER:
        ours = os.path.join(repo, 'mesh_3d_unity_exporter', name)
        unity = os.path.join(UNITY_EDITOR, name)
        if not os.path.exists(unity) or not os.path.exists(ours) or os.path.samefile(ours, unity):
            continue
        old = subprocess.run(['git', 'show', f'{before}:mesh_3d_unity_exporter/{name}'], cwd=repo,
                             capture_output=True).stdout
        with open(ours, 'rb') as f:
            new = f.read()
        with open(unity, 'rb') as f:
            theirs = f.read()
        if theirs in (old, new):
            temporary = unity + '.land'
            os.link(ours, temporary)
            os.replace(temporary, unity)
            step(f'relinked {unity} to the checkout\'s {name}')
        else:
            step(f'{unity} is no longer linked to the checkout\'s {name} and has changes master lacks: '
                 f'compare them, then ln -f one over the other')


parser = argparse.ArgumentParser(allow_abbrev=False)
parser.add_argument('branch', nargs='?')
parser.add_argument('-m', dest='message', help='the merge commit\'s message, if it takes one')
parser.add_argument('-F', dest='file', help='a file holding the merge commit\'s message')
parser.add_argument('--keep', action='store_true', help='keep the worktree, the branch and its CI branches')
parser.add_argument('--drop', action='store_true', help='clean up without merging or pushing')
parser.add_argument('--sync', action='store_true', help='in a worktree: bring master in, keeping uncommitted work')
args = parser.parse_args()
if args.sync and (args.drop or args.keep or args.message or args.file):
    parser.error('--sync takes no --drop, --keep, -m or -F')
if not args.sync and not args.branch:
    parser.error('give the branch to land')


def sync():
    here = git('rev-parse', '--show-toplevel')
    branch = git('branch', '--show-current', cwd=here)
    if args.branch and args.branch != branch:
        sys.exit(f'land.py: --sync runs in {args.branch}\'s worktree, not on {branch or "a detached HEAD"}')
    if git('rev-parse', '--path-format=absolute', '--git-dir', cwd=here) == \
            git('rev-parse', '--path-format=absolute', '--git-common-dir', cwd=here):
        sys.exit('land.py: --sync runs in a worktree, not the main checkout')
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
        step(f'{branch} has {ahead} commits of its own, so master comes in as a merge commit (Touch ID)')
        merged = git('merge', '--no-ff', '-q', '-m', f'Merge master into {branch}', 'master', cwd=here, check=False)
        if merged.returncode != 0:
            git('merge', '--abort', cwd=here, check=False)
            step(f'merging master failed, and was aborted:\n{(merged.stdout + merged.stderr).strip()}')
            failed = True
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


if args.sync:
    sync()
    sys.exit(0)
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
debian.reach('land.py')  # before anything changes, as it pushes to `local`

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
before = git('rev-parse', 'master', cwd=repo)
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
    relink_exporter(repo, before)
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
