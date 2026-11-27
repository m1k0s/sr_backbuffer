# Local CI

A git server and CI on our own machines: Gitea on debian.local runs
`.github/workflows/build.yml` on every push, on runners on debian (Linux, ESP32), the Windows VM
and the Mac. Sessions push their work there and get one answer (`tools/ci.py`); GitHub only gets
what you push. The plan, and what is still to do, is in [`TODO_ci.md`](../../TODO_ci.md).

```
 Mac: git push local ...  ──►  Gitea, debian.local:3000 (git over SSH on :2222)
      tools/ci.py               ├─ debian runner   ubuntu-latest   Linux, ESP32, coverage
                                ├─ win11vm runner  windows-latest  clang-cl, cl, regression.bat
                                └─ mac runner      macos-latest    Xcode debug and release
```

How it was set up, in order:

1. [Docker and Gitea on Linux](1_server.md)
2. [Gitea's first setup](2_first_setup.md): admin account, SSH key, repository, `local` remote,
   API token
3. [The Linux runner, and secrets](3_linux_runner.md)
4. [The Windows runner](4_windows_runner.md)
5. [The Mac runner](5_mac_runner.md), and macOS's Local Network privacy

| File | What it is |
|---|---|
| `compose.yaml` | Gitea and the debian runner, in Docker |
| `runner.yaml` | the debian runner's configuration |
| `runner-windows.yaml` | the Windows VM runner's configuration |
| `runner-macos.yaml` | the Mac runner's configuration |
| `macos/` | the Mac runner's app bundle `Info.plist` and launchd agent |
| `deploy.sh` | copies `compose.yaml` and `runner.yaml` to debian and starts them |
| `../ci.py` | runs the CI on a checkout's working tree and waits for the result |
