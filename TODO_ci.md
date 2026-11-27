# Local CI

Sessions verify their work by hand today: `regression.sh`, Xcode debug and release and every
`pio run` env on the Mac, then rsync and ssh to debian for Linux and through it to the Windows
VM for clang-cl and cl. That is ~100 s on the Mac (measured: regression 16.5 s, `pio run` 62 s
after a header edit, Xcode 12 s and 7 s), minutes more remotely, and many agent steps. The
plan: a local origin with its own CI, which runs `.github/workflows/build.yml` on every
machine, so that a session pushes and waits for one answer. GitHub stays the user's: nothing
reaches it unless the user pushes.

## Shape

```
 Mac (sessions)                   local origin (Gitea)
 git push local wip/<task>  ───►  queues build.yml
                                     ├─ debian   (docker: ubuntu-latest)   linux, regression, coverage
                                     ├─ debian   (host: esp32-hw)          pio run, codegen, flash + perf
                                     ├─ win11 VM (host: windows-latest)    clang-cl, cl, regression.bat
                                     └─ Mac      (host: macos)             Xcode debug and release
 tools/ci.sh waits, prints a line per job and the tail of a failing log
 the user pulls from local and pushes to GitHub when they choose
```

- **Gitea, not Jenkins or `act`.** Gitea's runner is act with a queue, history, runners on
  several machines and a git server; it reads `.github/workflows/` (no second pipeline to keep
  in step, as a Jenkinsfile would be). Forgejo would do too; Gitea's runner has more use on
  Windows hosts.
- **Pushing without committing.** `git push local $(git stash create || git rev-parse
  HEAD):refs/heads/wip/<task>` sends the working tree as a commit object without touching the
  branch, index or stash. AGENTS.md's "commit only when asked" gains a line allowing `wip/`
  pushes to `local`.
- **Debian takes the ESP32 work:** a runner with the boards plugged in permanently, the
  PlatformIO cache on its disk (a host directory, not `actions/cache`), and
  `platformio_local.ini` with the boards' serial numbers. Perf runs (`TEST_PERF=1`, flash, read
  serial) become a job a session can start.
- **Runner workspaces replace the rsync folders**, and with them the "a folder of your own"
  rules in the Linux and Windows notes.

## Where Gitea runs

In Docker on debian (`tools/ci/`), its data (repositories, `gitea.db`, `app.ini`, CI logs) in
`~/gitea/data` on the home disk: not on a TrueNAS share, as SQLite over NFS can corrupt. A
nightly `gitea dump` goes to a TrueNAS dataset, where ZFS snapshots and the UPS cover it. After
the TrueNAS CORE to SCALE upgrade, Gitea can move to SCALE's app, restored from a dump. Every
branch also lives on the Mac and master on GitHub; only CI history and `wip/` branches are
Gitea's alone. Runners never run on the TrueNAS box.

## GitHub

Sessions push to `local` only (`wip/<task>`, and `master` when the user says to); the user
pushes `master` to GitHub. Nothing on debian holds a GitHub credential, so no push mirror. Once
the repository is public, a scheduled job fast-forwards local `master` to GitHub's (fetching
needs no credential) and fails if both moved; until then the user does it by hand
(`git fetch origin && git push local origin/master:master`).

## Steps

1. Gitea up (`tools/ci/compose.yaml`), a `sr_backbuffer` repository, the Mac's checkouts with
   a `local` remote over SSH. (User: Docker on debian, the admin account, the Mac's SSH key, the
   API token sessions use, kept out of the repository.) Then the nightly dump.
2. Debian runner (`tools/ci/runner.yaml`): `ubuntu-latest` jobs in containers run Linux,
   regression, coverage, every ESP32 env and codegen. `esp32-hw:host`, for the boards, comes
   with step 6.
3. `tools/ci.sh`: push the working tree to `wip/<worktree>`, wait for the run through the API,
   print each job's result and a failing job's log tail; exit status for the whole.
4. Windows VM runner, `windows-latest:host`: Node.js on the host for `actions/checkout`; check
   `shell: cmd` (reported rough on act's Windows host mode).
5. Mac runner, `macos:host`: the macOS job's `if: github.event_name == 'workflow_dispatch'`
   becomes "or not on github.com" (`github.server_url`).
6. A hardware job on `esp32-hw`: flash a perf build to each board, collect `perf: begin` …
   `perf: end`, as an artifact; started by hand (`workflow_dispatch` with the env as input).
7. AGENTS.md: "Verify on every platform" becomes: while iterating, `regression.sh` (one or two
   configurations) and the build the change affects; before a commit, `tools/ci.sh`. The
   rsync and ssh how-tos in `platforms/linux` and `platforms/windows` shrink to what a person
   needs to look at the app there.

## Open

- ESP32 builds on debian aren't timed: a slower CPU than the Mac's, but six envs side by side
  and a warm cache.
- Several sessions pushing at once queue on the runners; one job per runner per machine to
  start with, more on debian if its cores allow.
