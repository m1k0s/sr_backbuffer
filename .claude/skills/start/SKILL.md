---
name: start
description: Start a task in a worktree of its own (the maintainer's setup), before its first edit or build. Use when the user types /start, says "start on", "work on", "pick up" or "fix" a task or issue, or when an edit is refused outside a worktree. Argument - an issue number, or what the task is; the worktree is named from it, never by the number.
---

# Start a task

The main checkout may hold another agent's uncommitted work: edit and build only in a worktree
of your own. Reading the main checkout is fine.

1. **Name the task**: a few words in `snake_case` saying what it does (`doc_switches`,
   `m3g_sprites`). Given an issue number, read the issue first (`tools/issues.py show N`) and
   name it from the title: never the number, which would reach the merge commit's subject
   (`Merge 1234: ...`), where no issue number goes. The name is the branch's, the worktree's
   (`../sr_backbuffer_TASK`) and the merge subject's.
2. **Make the worktree**, from anywhere in the repository:

   ```bash
   tools/land.py --start TASK
   ```

   It makes `../sr_backbuffer_TASK` on a new branch from master, with unsigned commits and the
   main checkout's `platformio_local.ini`. It refuses a name already used: `git worktree list`
   shows whose it is. Take another name rather than reusing someone else's.
3. **Enter it**: `EnterWorktree` with the absolute path it printed (`path`, not `name`, which
   would make a second worktree under `.claude/worktrees/`). A session already inside a
   worktree from `EnterWorktree` (a background job's) still makes its own with `--start` and
   switches to it.
4. **The issue**, if there is one: mark it started.

   ```bash
   tools/issues.py label N -a status/in_progress
   ```

   If it is `status/blocked` or waits on another issue, say so before starting.
5. **Performance**: before building an optimisation that adds real complexity, name an app in
   `apps/` that would gain and time it on a board (`/perf`): what the change could save of its
   frame. A scene made up for the purpose doesn't count. If no app gains, say so and stop there:
   whether to build it is the user's decision.
6. **Public API**: when the task adds or changes any, read what it touches, then stop before the
   first edit and show the user, even when a `TODO_<topic>.md` or the issue has the design:
   - the declarations as they will be in the header, every name included, and a call or two;
   - what it allocates, copies and keeps, and what it costs each frame;
   - each behaviour the design leaves open or that could surprise, with a recommendation.

   End the turn there and build once they agree. A change here costs a turn; after CI it costs
   ten and another run. Without public API, go straight on.

Then work as the root `AGENTS.md` says: commit on the branch once `tools/precommit.sh` passes,
with no review needed. The isolation guard's limits are under "Maintainer's setup" there.
Bring master in with `/sync`; land or drop the work with `/land`. A session that does neither
says it kept the worktree, and where.
