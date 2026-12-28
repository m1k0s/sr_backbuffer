# 4. The Windows runner

After [the Linux runner, and secrets](3_linux_runner.md), which also lists the secrets this one
adds. The runners on the Windows VM take the workflow's `windows-latest` jobs: build.bat debug and
release and regression.bat, with clang-cl and with cl.

## How it runs

act_runner 0.6.1 runs the jobs on the VM itself (host mode: no containers on Windows). Two
runners, `win11vm` and `win11vm2`, take one job each, so a run's cl and clang-cl jobs run
together. Not one runner with `capacity: 2`: a runner keeps one clone of each action under its
`workdir_parent`, refreshed by every job, and on Windows one job's open files stop the other's
refresh (`Unable to reset ... being used by another process`). So each has its own folders.
Scheduled tasks start them at boot as SYSTEM, so they run whether or not anyone is logged in,
and Remote Desktop sessions don't disturb them.

```
 win11 VM (libvirt, on debian; 8 processors, 16 GB)
   C:\act_runner\
     act_runner.exe     0.6.1, checked against Gitea's published SHA-256; both runners'
     config.yaml        from tools/ci/runner-windows.yaml
     .runner            its credentials, written when it registers
     cache\             actions/cache's
   C:\act_runner2\      the second: config.yaml from runner-windows-2.yaml, .runner, cache\
   C:\Program Files\ccache\   ccache.exe (step 6); C:\ccache\ its cache, both runners'
   C:\actions\          jobs' work folders (short: MSVC and MAX_PATH); C:\actions2\ the second's
   task "act_runner"    at boot, as SYSTEM: act_runner.exe daemon --config C:\act_runner\config.yaml
   task "act_runner2"   the same with --config C:\act_runner2\config.yaml
```

The VM reaches Gitea as `debian.local` (Windows resolves it over mDNS; `Resolve-DnsName` doesn't
show it, but connections work). Visual Studio's build tools were already installed for
`build.bat`; jobs find them the same way (`platforms/windows/compiler.bat`), and compile with
`tools/build/build.c`, as many at once as the VM has processors (`CI` is set).

The commands below run in an **elevated** PowerShell on the VM: over ssh
(`ssh -J debian.local <user>@192.168.122.60`, whose shell is PowerShell, elevated) or Remote
Desktop with *Run as administrator*.

## 1. Node.js and Git

In host mode a job uses the VM's own tools, and `actions/checkout` needs Node.js and git. With
winget, for all users (the runner runs as SYSTEM):

```powershell
winget install --id OpenJS.NodeJS.LTS -e --scope machine --silent --accept-package-agreements
winget install --id Git.Git -e --scope machine --silent --accept-package-agreements
```

Installed: Node.js 26.13.1 (MIT licence) and Git 2.56.1 (GPL v2). winget asks once to accept its
catalogue's terms (`--accept-source-agreements` accepts them). A new shell sees them on `PATH`.

## 2. act_runner

Download it and check it against the SHA-256 Gitea publishes beside it. Windows PowerShell 5.1
needs `-UseBasicParsing`, or Invoke-WebRequest fails to read the checksum:

```powershell
$ProgressPreference = "SilentlyContinue"
New-Item -ItemType Directory -Force C:\act_runner | Out-Null
$base = "https://dl.gitea.com/act_runner/0.6.1/act_runner-0.6.1-windows-amd64.exe"
Invoke-WebRequest $base -UseBasicParsing -OutFile C:\act_runner\act_runner.exe
Invoke-WebRequest "$base.sha256" -UseBasicParsing -OutFile C:\act_runner\act_runner.exe.sha256
$expected = ((Get-Content C:\act_runner\act_runner.exe.sha256 -Raw) -split "\s+")[0]
(Get-FileHash C:\act_runner\act_runner.exe -Algorithm SHA256).Hash -ieq $expected
```

The last line must print `True`; if not, delete the download. Then the configuration: copy
`tools/ci/runner-windows.yaml` to `C:\act_runner\config.yaml` (debian's `~/vm` is the VM's `Z:`,
so `scp` it to `debian.local:vm/` and `Copy-Item Z:\runner-windows.yaml C:\act_runner\config.yaml`).

## 3. Registering it

With a registration token from **sr_backbuffer → Settings → Actions → Runners → Create new
runner** (the one debian used works too, unless it was reset):

```powershell
C:\act_runner\act_runner.exe register --config C:\act_runner\config.yaml
```

It asks, and the token isn't echoed:

| Prompt | Answer |
|---|---|
| Instance URL | `http://debian.local:3000` |
| Token | paste it |
| Name | `win11vm` |
| Labels | leave empty: it takes `windows-latest:host` from the config |

It writes `C:\act_runner\.runner` and says it registered. Nothing else keeps the token.

## 4. Starting it at boot

A scheduled task as SYSTEM: at startup, with no run-time limit (Windows stops tasks after 72
hours otherwise), restarted a minute after it stops:

```powershell
$action = New-ScheduledTaskAction -Execute C:\act_runner\act_runner.exe -Argument "daemon --config C:\act_runner\config.yaml" -WorkingDirectory C:\act_runner
$trigger = New-ScheduledTaskTrigger -AtStartup
$settings = New-ScheduledTaskSettingsSet -ExecutionTimeLimit ([TimeSpan]::Zero) -RestartCount 999 -RestartInterval (New-TimeSpan -Minutes 1) -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -StartWhenAvailable
$principal = New-ScheduledTaskPrincipal -UserId SYSTEM -LogonType ServiceAccount -RunLevel Highest
Register-ScheduledTask -TaskName act_runner -Action $action -Trigger $trigger -Settings $settings -Principal $principal -Description "Gitea act_runner for debian.local (tools/ci/runner-windows.yaml)"
Start-ScheduledTask act_runner
```

**Settings → Actions → Runners** then lists `win11vm` online. Windows jobs queued before it
existed start at once, one after another.

## 5. The second runner

The same `act_runner.exe`, with folders of its own. Copy `tools/ci/runner-windows-2.yaml` to the
VM as in step 2, then:

```powershell
New-Item -ItemType Directory -Force C:\act_runner2 | Out-Null
Copy-Item Z:\runner-windows-2.yaml C:\act_runner2\config.yaml
C:\act_runner\act_runner.exe register --config C:\act_runner2\config.yaml
```

It asks as in step 3; its name is `win11vm2`. Then its task, as in step 4 (the same `$trigger`,
`$settings` and `$principal`):

```powershell
$action = New-ScheduledTaskAction -Execute C:\act_runner\act_runner.exe -Argument "daemon --config C:\act_runner2\config.yaml" -WorkingDirectory C:\act_runner2
Register-ScheduledTask -TaskName act_runner2 -Action $action -Trigger $trigger -Settings $settings -Principal $principal -Description "Gitea act_runner for debian.local (tools/ci/runner-windows-2.yaml)"
Start-ScheduledTask act_runner2
```

**Settings → Actions → Runners** then lists `win11vm` and `win11vm2` online.

## 6. ccache

The jobs compile through ccache when `C:\Program Files\ccache\ccache.exe` exists (build.yml puts
the folder first on `PATH`), caching in `C:\ccache`, which both runners share. The official
release, checked against the SHA-256 GitHub shows beside it on the release page:

```powershell
$ProgressPreference = "SilentlyContinue"
$zip = "$env:TEMP\ccache.zip"
Invoke-WebRequest https://github.com/ccache/ccache/releases/download/v4.14.4/ccache-4.14.4-windows-x86_64.zip -UseBasicParsing -OutFile $zip
(Get-FileHash $zip -Algorithm SHA256).Hash -ieq "e3084bd3660319dd27d561edb95e33a926b11ca1617985ea50ed8a2ec24fe80e"
Expand-Archive $zip "$env:TEMP\ccache_x" -Force
New-Item -ItemType Directory -Force "C:\Program Files\ccache" | Out-Null
Copy-Item "$env:TEMP\ccache_x\ccache-4.14.4-windows-x86_64\*" "C:\Program Files\ccache" -Recurse -Force
Remove-Item $zip, "$env:TEMP\ccache_x" -Recurse
```

The hash line must print `True`, as in step 2. No restart: the runners' `PATH` is left alone.
`Remove-Item -Recurse C:\ccache` empties the cache.

## 7. Defender's exclusions

Defender can take a program that a job has just built for malware, kill it and quarantine its file,
which fails the job (`tools/check/README.md`, "Failing on Windows alone"). So it leaves both
runners' work folders alone:

```powershell
Add-MpPreference -ExclusionPath C:\actions, C:\actions2
```

They apply within a minute. Each line of this check must end in `is excluded. Exit code is 0.`:

```powershell
"C:\actions", "C:\actions2" | ForEach-Object { & "$env:ProgramFiles\Windows Defender\MpCmdRun.exe" -CheckExclusion -Path $_ }
```

Defender then scans nothing that a job checks out or builds there, the actions it downloads
included. `C:\build` and `C:\verify`, where `tools/verify.sh --remote` builds, are still scanned.
`Remove-MpPreference -ExclusionPath C:\actions, C:\actions2` undoes it.

## Running it

- `tools/ci.py` waits for the Windows jobs too, `clang-cl` and `cl` at the same time, one on
  each runner.
- After changing `runner-windows.yaml`, copy it to `C:\act_runner\config.yaml` and restart the
  task: `Stop-ScheduledTask act_runner; Start-ScheduledTask act_runner`. The same for
  `runner-windows-2.yaml`, `C:\act_runner2` and `act_runner2`.
- To upgrade, stop both tasks, replace `act_runner.exe` (downloaded and checked as above), start
  them. `.runner` stays, so they don't register again.
- Its log goes to the task's console, which nobody sees; a job's log is in Gitea. To watch the
  runner itself, stop the task and run `act_runner.exe daemon --config C:\act_runner\config.yaml`
  in a console.
