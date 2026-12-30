---
name: land
description: Land a task's branch on master, or with --drop throw it away (the maintainer's setup). Use when the user types /land or /land --drop, says "land it", "merge it", "drop it" or "throw it away", and without being asked once work in a worktree is finished, before running CI on it or reporting it ready: it shows the merge message while CI runs, so that the user's "land it if CI passes" is the OK. Never lands a message the user hasn't seen. Bringing master in is /sync.
argument-hint: "[--drop]"
---

# Land or drop a task

`tools/land.py`'s header says what each mode checks and does. The task's name is its branch's.
With `--drop`, skip to Drop.

## Land

The user says OK once, to the merge message, and can say it while CI runs ("land it if CI
passes") and leave. Finished work goes through steps 1 to 6 without being asked, so the message
is on screen minutes before CI ends, never first shown with CI's result. An OK that comes before
the message was shown (a `/land`, or "land it once CI passes") starts at step 1, skipping what is
done already: show the message and ask.

**What the OK covers**: landing that message once CI passes, and, if master first gains something
that CI must test with it, syncing, CI again and landing, as often as it takes, with nothing more
asked. **What ends it**: a CI
failure, a sync with conflicts, or a change to the branch other than a clean sync, or to the
message. Then stop, land nothing and say what happened; once it is fixed and CI is running
again, show the message again and ask again.

1. **Commit everything**, `tools/precommit.sh` passing: landing refuses a worktree with
   changes. A fix found along the way is a commit of its own.
2. **Check what reviewers check**: a line under Unreleased in `CHANGELOG.md` for anything
   callers can see (API, behaviour, pixels); golden files updated with a change meant to alter
   pixels; the notes' word budgets when an `AGENTS.md` changed (`wc -w AGENTS.md */AGENTS.md
   */*/AGENTS.md`); no issue number in any commit message, in any form. Then the public headers'
   diff: if it adds declarations or fields that the user hasn't seen as they are now, names and
   comments included, show them and end the turn. Their review after CI costs another run.
3. **Preview**: `tools/land.py TASK` (it runs anywhere). Its `CI:` line judges the tree that the
   merge will make, by what CI reads (`tools/ci_inputs.py`): not notes, most tools or most
   comments, whichever side changed them. Do what it says and no more: no sync or run "to be safe".
   - `not needed`, or what lands `passed`: skip step 4, even if master has moved.
   - It names `--sync`: `/sync`, without asking, then step 4.
   - Otherwise: step 4.
4. **Start CI**: `tools/ci.py` in the background, unpiped. Wait first for any board timing or check
   whose result could still change the code: a run on a tree that then changes is wasted. With the
   local CI down, `tools/verify.sh --remote`. `--no-ci` only when the user says so.
5. **Message**, as soon as CI has started. Write the merge message to a file outside the
   worktree, its path written out (the guard refuses variables): the job's `tmp/` folder, or the
   session's scratch folder. Its subject is `Merge TASK: ` then what changed and why, as in
   `git log --merges`; a body only when the subject can't carry it. An issue's closing comment,
   if it says more than the commit, goes in another file. Load `ExitWorktree` in the same turn.
6. **Ask**, while CI runs: summarise the preview (commits, files), show the message whole, name
   the issues landing will close, and say that CI takes about 8 minutes, or why it isn't needed.
   If the preview had a `context:` line, suggest in the same message that the user runs
   `/compact` with their OK: landing takes 10 to 20 more turns, each of which reads the whole
   context again. Name the message's file, the issues it closes and the CI run there too, so
   that the summary keeps them. Then ask, in a paragraph of its own, whether to land it (if CI
   passes), and end the turn.
   An OK while CI runs: say that you will land it when CI passes, and end the turn again. When CI
   finishes, read its output's end:
   - **Passed, with the OK**: step 7.
   - **Passed, without it yet**: say so, and that the message above waits for the OK. Wait for
     it, with no timer.
   - **Failed**: the OK, if given, has ended. Report what failed; one that looks unrelated to the
     change is in `tools/ci/AGENTS.md`. Fix and commit what is the branch's, then go back to
     step 3.
7. **Land**, with the OK and CI passed or not needed:
   - `ExitWorktree` with `keep` (`land.py` removes the worktree and the branch itself). If it
     answers that there is no active session to exit, this session was launched in the worktree
     (a forked or background one). If it answers that it stays because the folder it started in
     is gone (an earlier landing removed it), it has nowhere to go back to. Either way it can't
     leave the worktree, and removing the folder would break it. Land with `--keep`, which
     runs in the worktree too, and tell the user to run `tools/land.py TASK --drop` in the main
     checkout once this session has ended, which cleans up a landed branch.
   - Check with `pwd`, in a call of its own, that the session is in the main checkout: after a
     resume it can be back in the worktree though `ExitWorktree` said it left. Then land with
     `--keep`, as above.
   - In the main checkout, in the background, unpiped, with each issue the work finishes:

     ```bash
     tools/land.py TASK -F FILE --close N [--comment FILE]
     ```

     The merge is signed: tell the user it is waiting for Touch ID. `--keep` keeps the worktree,
     the branch and its CI branches for more work.
   - Refused because master has changed what CI reads: go back into the worktree, `/sync`, run CI
     again and come back to this step when it passes. The OK still holds: say in a line that it is
     happening, and don't ask. It lands without them (`--no-ci`) only if the user says so.
   - The signature failed, as when nobody was there for Touch ID: nothing landed. Say so and wait
     for the user, then start this step again; the OK still holds.
8. **After**: read `land.py`'s output, which names the merge commit, the issues closed, those
   they unblock and master's run, and report what is left, with any sync and CI run since the OK.

   `land.py` pushes master to `local` only: GitHub is the user's (`git push`, Touch ID).

## Drop

Work not worth landing: commit what might be wanted later, `ExitWorktree`, then in the main
checkout `tools/land.py TASK --drop` (the user runs it, after this session, if `ExitWorktree`
can't leave, as in step 7). It prints the commit the branch was at: give it to the
user, who can bring it back with `git branch TASK COMMIT` until git collects it. An issue it
was for goes back to `status/ready`, or is closed with `wontdo` and the reason.
