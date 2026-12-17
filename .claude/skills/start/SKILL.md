---
name: start
description: Start a task in a worktree of its own (the maintainer's setup), before its first edit or build. Use when the user types /start, says "start on", "work on", "pick up" or "fix" a task or issue, or when an edit is refused outside a worktree. Argument - a task name or an issue number.
---

# Start a task

The main checkout may hold another agent's uncommitted work: edit and build only in a worktree
of your own. Reading the main checkout is fine.

1. **Name the task**: a few words in `snake_case` saying what it does (`doc_switches`,
   `m3g_sprites`), from the issue's title when there is one. It names the branch, the worktree
   and the merge commit's subject.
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
4. **The issue**, if there is one: read it, then mark it started.

   ```bash
   tools/issues.py show N
   tools/issues.py label N -a status/in_progress
   ```

   If it is `status/blocked` or waits on another issue, say so before starting.

Then work as the root `AGENTS.md` says: commit on the branch once `tools/precommit.sh` passes,
with no review needed. The isolation guard's limits are under "Maintainer's setup" there.
Bring master in, land or drop the work with `/land`. A session that does neither says it kept
the worktree, and where.
