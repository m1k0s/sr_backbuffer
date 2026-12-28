---
name: sync
description: Bring master into the task's worktree, keeping uncommitted work (the maintainer's setup). Use when the user types /sync, or says "bring master in", "sync with master", "update from master" or "rebase on master".
---

# Bring master in

In the task's worktree, on its branch:

```bash
tools/land.py --sync
```

It fast-forwards the main checkout's master to Gitea's, which gains GitHub's commits by itself,
sets uncommitted work aside under `refs/sync/BRANCH`, fast-forwards the branch to master or
merges master in, then puts the work back. No rebase: the branch's commits keep their hashes.

Conflicts are listed and left marked, the merge in progress. Resolve them, run
`tools/precommit.sh`, commit the merge, then `git stash apply refs/sync/BRANCH` to put back
the work it set aside. Report what master brought in (`git log --oneline HEAD@{1}..HEAD`) and
anything that touches this task's files.
