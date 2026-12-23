---
name: land
description: Land a task's branch on master, or with --drop throw it away (the maintainer's setup). Use when the user types /land or /land --drop, says "land it", "merge it", "drop it" or "throw it away", and without being asked once work in a worktree is finished, before running CI on it or reporting it ready: its report shows the merge message, so that the user's "land it" is the OK. Never lands a message the user hasn't seen. Bringing master in is /sync.
argument-hint: "[--drop]"
---

# Land or drop a task

`tools/land.py`'s header says what each mode checks and does. The task's name is its branch's.
With `--drop`, skip to Drop.

## Land

The user says OK once. Finished work goes through steps 1 to 6 without being asked, so the
report that CI passed is step 6's, never "ready for `/land`". A `/land` or "land it" that
answers that report is the OK: go straight to step 7, showing and asking nothing again, if the
branch's tip is the one reported. Otherwise start at step 1, skipping what is done already (CI
on the same tree), and ask at step 6: the user hasn't seen the message.

1. **Commit everything**, `tools/precommit.sh` passing: landing refuses a worktree with
   changes. A fix found along the way is a commit of its own.
2. **Check what reviewers check**: a line under Unreleased in `CHANGELOG.md` for anything
   callers can see (API, behaviour, pixels); golden files updated with a change meant to alter
   pixels; the notes' word budgets when an `AGENTS.md` changed (`wc -w AGENTS.md */AGENTS.md
   */*/AGENTS.md`); no issue number in any commit message, in any form.
3. **Has master moved?** `git rev-list --count HEAD..master`, unless the branch changes only
   `*.md`, `docs/` or `.claude/`. When it isn't 0, ask whether to sync first, yes or no, in a
   paragraph of its own, after a line on what master brought (`git diff --stat HEAD...master`).
   Yes: CI tests what lands. No: the merge is a tree no one tested, and master's own run checks
   it, every job, after it lands. Ask in text, not with AskUserQuestion, which waits for ever:
   run `sleep 300` in the background and end the turn. An answer stops the timer (TaskStop); if
   it fires first, the user is away: say so and take yes. Yes is `/sync`, before CI.
4. **CI**, unless the branch changes only `*.md`, `docs/` or `.claude/`: say it takes about 8
   minutes, then run `tools/ci.py` in the background, unpiped, and read its end when it
   finishes. Wait first for any board timing or check whose result could still change the code:
   a run on a tree that then changes is wasted. A failure is fixed and committed, and CI run again; one that looks unrelated to
   the change is in `tools/ci/AGENTS.md`. With the local CI down, `tools/verify.sh --remote`.
   `--no-ci` only when the user says so.
5. **Preview and message.** Run `tools/land.py TASK` (it runs anywhere) and write the merge
   message to a file outside the worktree, its path written out (the guard refuses variables):
   the job's `tmp/` folder, or the session's scratch folder. Its subject is `Merge TASK: ` then
   what changed and why, as in `git log --merges`; a body only when the subject can't carry it.
   An issue's closing comment, if it says more than the commit, goes in another file. Load
   `ExitWorktree` in the same turn.
6. **Ask.** Report CI's result, summarise the preview (commits, files, CI status) and show the
   message whole, then ask for the OK in a paragraph of its own, naming the issues landing will
   close. Wait for it, with no timer: a message changed since is shown again, unless the user
   gave its exact words. If master moved during CI, say so, and that syncing means running CI
   again: the OK lands it as it is.
7. **Land**, on the OK:
   - `ExitWorktree` with `keep` (`land.py` removes the worktree and the branch itself). If it
     answers that there is no active session to exit, this session was launched in the worktree
     (a forked or background one). If it answers that it stays because the folder it started in
     is gone (an earlier landing removed it), it has nowhere to go back to. Either way it can't
     leave the worktree, and removing the folder would break it. Land with `--keep`, which
     runs in the worktree too, and tell the user to run `tools/land.py TASK --drop` in the main
     checkout once this session has ended, which cleans up a landed branch.
   - In the main checkout, in the background, unpiped, the preview's last line with each issue
     the work finishes:

     ```bash
     tools/land.py TASK -F FILE --master SHA --close N [--comment FILE]
     ```

     SHA is master as the user was last told of it, so no count is needed first. The merge is
     signed: tell the user it is waiting for Touch ID. `--keep` keeps the worktree, the branch
     and its CI branches for more work.
   - Refused because master has moved: others land while the user reads. Go back into the
     worktree and ask step 3's question again, timer and all. No lands it as it is, with the new
     SHA. After a yes, `/sync` and CI: the OK still holds if the sync had no conflicts and CI
     passes. Otherwise go back to step 5.
8. **After**: read `land.py`'s output, which names the merge commit, the issues closed and those
   they unblock, and report what is left.

   `land.py` pushes master to `local` only: GitHub is the user's (`git push`, Touch ID).

## Drop

Work not worth landing: commit what might be wanted later, `ExitWorktree`, then in the main
checkout `tools/land.py TASK --drop` (the user runs it, after this session, if `ExitWorktree`
can't leave, as in step 7). It prints the commit the branch was at: give it to the
user, who can bring it back with `git branch TASK COMMIT` until git collects it. An issue it
was for goes back to `status/ready`, or is closed with `wontdo` and the reason.
