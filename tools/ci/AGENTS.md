# tools/ci

The local origin and CI server: Gitea in Docker on debian.local (`compose.yaml`, started by
`deploy.sh`), and runners on debian, the Windows VM and the Mac. How each was set up is in
`README.md` and the numbered guides beside it; what is still to do is in issues
(`tools/issues.py list -s Gitea`).

- The user owns its accounts and credentials: the admin account, SSH keys, API and runner
  tokens. Never create an account, or put a token in a file, a command line or a URL.
  `tools/ci.py` reads the user's token, `write:repository` so that it can rerun a job, from the
  macOS keychain (item `gitea-local`).
- The Windows VM has two runners of one job each, `C:\act_runner` (act_runner.exe, `config.yaml`
  from `runner-windows.yaml`, `.runner`) and `C:\act_runner2` (from `runner-windows-2.yaml`),
  started at boot as SYSTEM by the scheduled tasks `act_runner` and `act_runner2`: no one need be
  logged in. Not one runner of two: its jobs share its clones of actions, and fail when one has
  them open. After changing a config, copy it there and restart its task.
- `no runner` for the Windows jobs, from `tools/ci.py`: both runners can hang, offline in Gitea
  while their tasks still say `Running`, so nothing restarts them. No job is on them then:
  restart both without asking the user, from the Mac:

  ```bash
  ssh -J debian.local 192.168.122.60 'Stop-ScheduledTask act_runner; Stop-ScheduledTask act_runner2; Start-Sleep 3; Start-ScheduledTask act_runner; Start-ScheduledTask act_runner2'
  ```

  Then follow the same run with `tools/ci.py --run N`: its queued jobs start by themselves, after
  any older run's. If they still get `no runner`, use `tools/verify.sh --remote`, which needs no
  runner. Say in the final report that you restarted them.
- debian's jobs share its 31 GB with the user's desktop session, the board runner and the VM. GCC
  takes 2.9 GB for `sr_3d` under the sanitizers, so that job compiles five at once (`SR_JOBS` in
  `build.yml`), and `runner.yaml` limits each job to 20 GB (the Linux job's peak is 15) and has the
  kernel kill jobs before anything else. `Killed signal terminated program cc1` is that limit:
  before CI, compare one compile's peak memory (`/usr/bin/time -v`) with master's when a change
  adds copies of the scanline loops.
- The Mac's runner is `~/act_runner/ActRunner.app`, started at login by the launchd agent
  `com.gitea.act_runner`. macOS's Local Network privacy blocks a background program from the LAN
  unless it is an app bundle the user allowed (`5_mac_runner.md`); `connect: no route to host`
  means it isn't allowed, or is listed but off.
- A `Killed: 9` in a Mac step's first second is macOS reusing a dead extension's PID
  (filecoordinationd logs `Detected process suspension: <pid>`), not the change: `tools/ci.py`
  reruns the job itself, or says why it couldn't (then `--again`); a reboot clears it. Not ours
  to fix (issue `Mac runner: xcodebuild killed by PID reuse`).
- The Mac's runner builds only the Mac apps; every `pio run` and board job is on debian. So the
  Mac's own boards and PlatformIO builds (`tools/board.py`) are independent of a CI run: start
  them while `tools/ci.py` runs.
- debian's second runner, `debian-hw` (`~/act_runner_hw`, the systemd user service
  `act_runner_hw`), flashes and times the boards plugged into debian (`6_hardware.md`): don't
  flash them by hand while it may be running a job.
- PlatformIO is one version everywhere: `PLATFORMIO_VERSION` in `build.yml`, debian's
  `~/.platformio` (the board jobs) and the Mac's. To bump it, change all three
  (`~/.platformio/penv/bin/pip install platformio==<version>`); `pio upgrade` takes the newest,
  whatever is pinned.
- What runs is `pioarduino`, a fork of PlatformIO that the ESP32 platform installs over it and doesn't
  keep up to date. A board job's `IncompatiblePlatform: ... depends on PlatformIO Core` means that
  debian's is too old for the platform that `platformio.ini` names (6.2.0.post1 counts as older than
  6.2.0). With the user's OK, give debian the version that `pip list` shows on the Mac:
  `~/.platformio/penv/bin/pip install pioarduino==<version>`.
- Gitea runs expressions that GitHub refuses, and GitHub then runs none of the workflow's jobs:
  a context only where GitHub's table allows it (no `runner` or `env` in a job's `env:`; set
  such a value through `GITHUB_ENV` in a step). `check_workflows.py` checks this, in
  `tools/precommit.sh` and the Linux job.
- Gitea titles a step with its `name:`, or `Run ` and its `run:` line, as written: it expands
  neither `${{ }}` nor a shell's variables there. A step shared by a matrix's jobs can't show
  their values: give it a literal name; the job's title shows the matrix.
- A job's log is on Gitea's page for its run, and on debian as
  `~/gitea/data/gitea/actions_log/<owner>/<repo>/<nn>/<task>.log.zst` (`zstd -dc`) once it ends.
- Its data is `~/gitea/data` on debian, nowhere else: don't move it onto a network share
  (SQLite over NFS can corrupt). Upgrade by changing an image's version and deploying again.
- `follow_github.yml` fast-forwards its `master` to GitHub's every hour. It fails when both have
  moved: the user merges them (`2_first_setup.md`, "The `local` remote"). A push made with a job's
  token, as its is, starts no workflow.
- A workflow with a `schedule` is disabled on GitHub (`gh workflow disable <file>`), where it would
  make an empty run each time.
- Its backups (`1_server.md`): a nightly `gitea dump` into `~/gitea_backups` on debian, copied to
  the Mac's `~/Backups/gitea` by `backup.yml`, and a nightly copy of `~/gitea/data` on TrueNAS,
  whose snapshots keep the older ones. Restore a dump by its SQL, not the `gitea.db`
  inside it. `backup.yml` also commits GitHub's issues to `backup/github_issues` on `local`, which
  never goes to GitHub.
- Docker shares debian's firewall with libvirt: after a change to Docker's networking, check
  that the Windows VM still answers (`ssh -J debian.local <user>@192.168.122.60`).
