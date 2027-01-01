# 5. The Mac runner

After [the Windows runner](4_windows_runner.md). The runner on the Mac takes the workflow's
`macos-latest` job: `platforms/macos/build.sh` for each app (the Command Line Tools, step 0,
through ccache, step 4). On GitHub that job still runs only when started by hand; on the local
Gitea it runs on every push.

## How it runs

act_runner 0.6.1 runs the job on the Mac itself, as you, one job at a time, in act_runner's
default work folders (`~/.cache/act`). A launchd agent starts it at login and restarts it if it
stops, so it runs while you're logged in and the Mac is awake; when it isn't, `tools/ci.py`
reports the macOS job as `no runner`.

```
 ~/act_runner/
   ActRunner.app/                 the runner, in an app bundle of its own (see Local Network)
     Contents/Info.plist          from tools/ci/macos/Info.plist
     Contents/MacOS/act_runner    act_runner 0.6.1, checked against Gitea's SHA-256
   config.yaml                    from tools/ci/runner-macos.yaml
   .runner                        its credentials, written when it registers
   cache/                         actions/cache's
   runner.log                     its log
 ~/Library/LaunchAgents/com.gitea.act_runner.plist   from tools/ci/macos/, HOME filled in
```

Jobs run as you, so they can read and change anything your account can: only this repository's
own workflow runs on this runner.

## Two macOS obstacles

Both cost an hour to find; both apply to anything else that reaches the LAN from a launchd agent.

- **Local Network privacy.** macOS blocks programs started in the background from reaching
  machines on the LAN (`connect: no route to host`) until you allow them in **System Settings →
  Privacy & Security → Local Network**. A bare executable can't be allowed: the prompt names it
  `<unknown>` and the permission attaches to nothing. Hence the bundle, whose `Info.plist` gives
  it an identity (`com.gitea.act_runner`, "ActRunner") and a reason
  (`NSLocalNetworkUsageDescription`), and the agent's `AssociatedBundleIdentifiers`, which ties
  the agent to it. Even after clicking **Allow** on the prompt, check the list: ActRunner was
  there but **off**.
- **`.local` names.** A background program, and the jobs it starts, don't resolve `debian.local`
  (macOS answers `.local` names over mDNS), and the router's DNS doesn't know it. So debian has a
  fixed address, reserved at the router, and the Mac maps the name in `/etc/hosts`:

  ```bash
  echo '192.168.0.191 debian.local' | sudo tee -a /etc/hosts
  ```

## 0. The Command Line Tools

The builds need clang, `codesign` and `dsymutil`, which come with Apple's Command Line Tools
(Xcode has them too, but isn't needed):

```bash
xcode-select --install
```

## 1. act_runner, in its bundle

```bash
mkdir -p ~/act_runner/ActRunner.app/Contents/MacOS && cd ~/act_runner
base=https://dl.gitea.com/act_runner/0.6.1/act_runner-0.6.1-darwin-arm64
curl -sSfL -o ActRunner.app/Contents/MacOS/act_runner "$base"
[ "$(curl -sSfL "$base.sha256" | awk '{print $1}')" = "$(shasum -a 256 ActRunner.app/Contents/MacOS/act_runner | awk '{print $1}')" ] && echo checksum ok
```

If it doesn't print `checksum ok`, delete the download. Then, from a checkout, the bundle's
`Info.plist`, an ad hoc signature over the whole bundle (which is what gives it an identity;
the checksum above no longer matches afterwards, as the signature is part of the file), and the
configuration:

```bash
cp tools/ci/macos/Info.plist ~/act_runner/ActRunner.app/Contents/Info.plist
chmod +x ~/act_runner/ActRunner.app/Contents/MacOS/act_runner
codesign --force -s - ~/act_runner/ActRunner.app
cp tools/ci/runner-macos.yaml ~/act_runner/config.yaml
```

## 2. Registering it

With a registration token from **sr_backbuffer → Settings → Actions → Runners → Create new
runner**, in Terminal:

```bash
cd ~/act_runner && ActRunner.app/Contents/MacOS/act_runner register --config config.yaml
```

| Prompt | Answer |
|---|---|
| Instance URL | `http://debian.local:3000` |
| Token | paste it |
| Name | `mac` |
| Labels | leave empty: it takes `macos-latest:host` from the config |

## 3. The login agent

```bash
sed "s|HOME|$HOME|g" tools/ci/macos/com.gitea.act_runner.plist > ~/Library/LaunchAgents/com.gitea.act_runner.plist
launchctl bootstrap gui/$(id -u) ~/Library/LaunchAgents/com.gitea.act_runner.plist
```

The agent puts `/opt/local/bin` on the runner's `PATH`, where MacPorts' Node.js is
(`actions/checkout` needs it). It sets no `ProcessType`: as `Background`, macOS keeps the
jobs on the efficiency cores and throttles their I/O, and a build takes seven times as long. macOS now asks whether ActRunner may find devices on local
networks: **Allow**, then check that it's on in **Local Network**. The log should say
`declare successfully`:

```bash
tail -1 ~/act_runner/runner.log
```

## 4. ccache

`build.sh` compiles through ccache when it is on `PATH`, which the agent's `/opt/local/bin` is;
the job caches in `~/Library/Caches/ccache`. From MacPorts:

```bash
sudo port install ccache
```

No restart. `ccache -C` empties the cache.

## Running it

- Restart it: `launchctl kickstart -k gui/$(id -u)/com.gitea.act_runner`. Stop it for good:
  `launchctl bootout gui/$(id -u)/com.gitea.act_runner`.
- After changing `runner-macos.yaml`, copy it to `~/act_runner/config.yaml` and restart.
- To upgrade, stop it, replace `ActRunner.app/Contents/MacOS/act_runner` (downloaded and checked
  as above), sign the bundle again and start it. The new signature may make macOS ask about
  Local Network again.

## Moving to a new Mac

The runner is registered afresh, never copied: two Macs with one `.runner` share an identity. The
old Mac's goes first, as both would take `macos-latest` jobs. Jobs go by the label, so the new
runner can have any name.

1. In Gitea, **Actions → backup → ⋯ → Disable Workflow**: it would fail until the new Mac reaches
   debian, or copy a dump of 35 GB to the old one.
2. On the old Mac, stop the runner for good, then delete it in **Settings → Actions → Runners**:

   ```bash
   launchctl bootout gui/$(id -u)/com.gitea.act_runner
   ```

   ```bash
   rm ~/Library/LaunchAgents/com.gitea.act_runner.plist
   ```

3. Give the new Mac an SSH key of its own, and add its public half to Gitea (**Settings → SSH / GPG
   Keys**, which `tools/ci.py` pushes with) and to debian's `~/.ssh/authorized_keys` (which
   `backup.yml` copies the dumps with).
4. On the new Mac, follow this page from the `/etc/hosts` line in "Two macOS obstacles" to step 4.
   Node.js comes from MacPorts too.
5. Make a new API token for `tools/ci.py` and put it in the new Mac's keychain
   ([2_first_setup.md](2_first_setup.md), step 5). It isn't the runner's registration token, and
   copying files doesn't bring the keychain.
6. Run `tools/ci.py`: the macOS job should pass, with the new runner's name beside it.
7. Log in to GitHub, which `backup.yml` exports the issues from, with the `project` scope that
   `tools/issues.py` needs and without touching git's own login or keys:

   ```bash
   gh auth login -h github.com -p ssh --skip-ssh-key -w -s project
   ```

   Then enable the workflow again and run it once by hand.
8. Put PlatformIO on MacPorts' Python. Its VS Code extension installs a portable Python whose
   `lzma` needs Homebrew's `xz`, so `tools/precommit.sh` and `tools/board.py` fail with
   `Library not loaded: /opt/homebrew/opt/xz/lib/liblzma.5.dylib`. MacPorts' Python of the same
   version (3.11) keeps the packages already installed:

   ```bash
   sudo port install python311
   ```

   ```bash
   cd ~/.platformio/penv/bin && rm python python3 python3.11 && /opt/local/bin/python3.11 -m venv --upgrade --without-pip ~/.platformio/penv
   ```

   Then add these to VS Code's user settings, so that the extension uses that Python too if it
   makes its environment again. It looks only for `python3` and `python`, which MacPorts has in
   this folder and not in `/opt/local/bin`; without the folder it would take Apple's 3.9, too old
   for the ESP32 platform:

   ```json
   "platformio-ide.useBuiltinPython": false,
   "platformio-ide.customPATH": "/opt/local/Library/Frameworks/Python.framework/Versions/3.11/bin"
   ```

9. Install Docker's command-line client, which `tools/check/esp_idf.sh`, `tools/verify.sh --remote`
   and `tools/board.py --esp-idf` run. Docker Desktop isn't needed: MacPorts' port is the client
   alone, and debian's Docker does the work, over the SSH key of step 3:

   ```bash
   sudo port install docker
   ```

   ```bash
   DOCKER_HOST=ssh://debian.local tools/check/esp_idf.sh
   ```

   `tools/verify.sh --remote` sets `DOCKER_HOST` itself; `tools/board.py --esp-idf` needs it set.
10. Delete the old Mac's API token and its SSH key, in Gitea and on debian.
