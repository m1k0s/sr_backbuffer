---
name: retro
description: Retrospective of agent sessions in this repository - what cost turns, tokens or wall time that a tool, a note or a habit would have saved. Use when the user types /retro, asks to examine or review a past session, or a session start says flagged sessions are waiting for a retro. Arguments - a session id, `--issue N`, `--branch NAME` or `--since 7d`; none means the flagged sessions since the last retro.
---

# Retro

Find what made past sessions slow or expensive, and propose the cheapest fixes. Change nothing
until the user picks which to do.

## 1. Digest

```bash
python3 tools/retro.py digest [ARGS]      # ARGS as given; none: the flagged sessions since the last retro
```

Work from the digest. It gives each session's turns, cache reads (what a long context costs:
every turn re-reads it), peak context, each prompt with the turns and tokens it took, `ci.py`
runs and failures, tool errors and guard refusals, repeated commands, the largest results and
the agents' own `friction:` lines. To explain something the digest shows, list the session's turns:
`python3 tools/retro.py turns SESSION [REGEX]` (`'^(says|USER)'` gives its course; `--results 2000`
adds what matching calls printed). Never read a transcript whole (they run to 30 MB).

## 2. Find causes

For each cost worth more than a few turns or a few minutes, find why it happened, and sort it into
one of these:

- **Tool gap**: a tool that failed late, said too little, or had no option for what was needed
  (the session patched, grepped logs or wrote throwaway scripts instead).
- **Missing note**: a trap an `AGENTS.md` doesn't mention, found the hard way.
- **Wrong note**: a note that sent the session the wrong way, or that it read and still missed.
- **Habit**: something for the user or the session to do differently, such as starting a new
  session for a new design or running `regression.sh` everywhere before `ci.py`.

Before proposing anything, look for it already done or decided: `python3 tools/issues.py list
--all -s WORD`, the `AGENTS.md` notes, and `git log --oneline -20 -- tools`. A cost that a fix
already landed for is a check on that fix: say whether it worked.

## 3. Report

A short report: where the turns and tokens went, with numbers, then the suggestions, the best
payoff first. Each gives its kind, what to change (file and roughly how big), and the turns or
minutes it would have saved. Several sessions with the same cause count as one suggestion,
ranked higher. Leave out what cost less than it would to fix.

## 4. Act on what the user picks

Build the picked items in a worktree, as any other change (the root `AGENTS.md`). File the rest
the user wants kept as issues (`tooling` or the area's label). A note goes in the `AGENTS.md` of
the folder it concerns, within its word budget. Then mark the retro done, so the next session
start counts from here:

```bash
python3 tools/retro.py mark
```
