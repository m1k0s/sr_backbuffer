---
name: land
description: Land a task's branch on master, bring master into its worktree, or drop it (the maintainer's setup). Use when the user types /land, says "land it", "merge it", "bring master in", "sync with master", "drop it" or "throw it away", or when finished work in a worktree is ready for master. Never lands without the user's OK on the preview and the merge message.
---

# Land, sync or drop a task

`tools/land.py`'s header says what each mode checks and does. The task's name is its branch's.

## Bring master in

In the worktree: `tools/land.py --sync`. Conflicts are listed and left marked: resolve them,
commit the merge, then `git stash apply refs/sync/BRANCH` if it set uncommitted work aside.

## Land

1. **Commit everything**, `tools/precommit.sh` passing: landing refuses a worktree with
   changes. A fix found along the way is a commit of its own.
2. **Check what reviewers check**: a line under Unreleased in `CHANGELOG.md` for anything
   callers can see (API, behaviour, pixels); golden files updated with a change meant to alter
   pixels; the notes' word budgets when an `AGENTS.md` changed (`wc -w AGENTS.md */AGENTS.md
   */*/AGENTS.md`); no issue number in any commit message, in any form.
3. **CI**, unless the branch changes only `*.md`, `docs/` or `.claude/`: say it takes about 8
   minutes, then run `tools/ci.py` in the background, unpiped, and read its end when it
   finishes. A failure is fixed and committed, and CI run again; one that looks unrelated to
   the change is in `tools/ci/AGENTS.md`. With the local CI down, `tools/verify.sh --remote`.
   `--no-ci` only when the user says so.
4. **Preview and message.** Run `tools/land.py TASK` (it runs anywhere) and write the merge
   message to a file outside the worktree, its path written out (the guard refuses variables):
   the job's `tmp/` folder, or the session's scratch folder. Its subject is `Merge TASK: ` then
   what changed and why, as in `git log --merges`; a body only when the subject can't carry it.
5. **Ask.** Report CI's result, summarise the preview (commits, files, CI status) and show the
   message whole, then ask for the OK in a paragraph of its own. Wait for it: a change to the
   message means a new preview.
6. **Land**, on the OK:
   - `ExitWorktree` with `keep` (`land.py` removes the worktree and the branch itself).
   - In the main checkout: `tools/land.py TASK -F FILE` in the background, unpiped. The merge
     is signed: tell the user it is waiting for Touch ID. `--keep` keeps the worktree, the
     branch and its CI branches for more work.
7. **After**: close each issue it finishes, naming the merge commit, and report what is left.

   ```bash
   echo 'Done in abc1234.' | tools/issues.py close N
   ```

   `land.py` pushes master to `local` only: GitHub is the user's (`git push`, Touch ID).

## Drop

Work not worth landing: commit what might be wanted later, `ExitWorktree`, then in the main
checkout `tools/land.py TASK --drop`. It prints the commit the branch was at: give it to the
user, who can bring it back with `git branch TASK COMMIT` until git collects it. An issue it
was for goes back to `status/ready`, or is closed with `wontdo` and the reason.
