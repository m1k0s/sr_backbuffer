# Local CI

A git server and CI on our own machines: Gitea on debian.local runs
`.github/workflows/build.yml` on every push, on runners on debian (Linux, ESP32), the Windows VM
and the Mac. Sessions push their work there and get one answer (`tools/ci.py`); GitHub only gets
what you push, and Gitea's `master` follows GitHub's (`follow_github.yml`). What is still to do is
in issues (`tools/issues.py list -s Gitea`).

```
 Mac: git push local ...  ──►  Gitea, debian.local:3000 (git over SSH on :2222)
      tools/ci.py               ├─ debian runner   ubuntu-latest   Linux, ESP32, coverage
                                ├─ win11vm runners windows-latest  clang-cl, cl, regression.bat
                                ├─ mac runner      macos-latest    Mac apps, debug and release
                                └─ debian-hw       esp32-hw        perf suite on the boards
```

How it was set up, in order:

1. [Docker and Gitea on Linux](1_server.md)
2. [Gitea's first setup](2_first_setup.md): admin account, SSH key, repository, `local` remote,
   API token
3. [The Linux runner, and secrets](3_linux_runner.md)
4. [The Windows runner](4_windows_runner.md)
5. [The Mac runner](5_mac_runner.md), and macOS's Local Network privacy
6. [Runs on debian's boards](6_hardware.md): `tools/ci.py --perf <env>`, `--board <env>`

| File | What it is |
|---|---|
| `compose.yaml` | Gitea and the debian runner, in Docker |
| `runner.yaml` | the debian runner's configuration |
| `job-ubuntu.Dockerfile` | the image of the debian runner's jobs |
| `runner-windows.yaml`, `runner-windows-2.yaml` | the Windows VM's two runners' configurations |
| `runner-macos.yaml` | the Mac runner's configuration |
| `macos/` | the Mac runner's app bundle `Info.plist` and launchd agent |
| `runner-esp32.yaml`, `debian/` | debian's runner for its boards, its systemd user service, and the nightly `gitea dump` (backups: `1_server.md`) |
| `../board.py` | flashes a board with a build, reads its output, flashes the normal build back |
| `deploy.sh` | copies `compose.yaml` and `runner.yaml` to debian, builds the jobs' image and starts them, and installs the nightly dump |
| `../ci.py` | runs the CI on a checkout's working tree and waits for the result |
| `../ci_inputs.py` | what the CI reads in a tree, so which changes need a run |
