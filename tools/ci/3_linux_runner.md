# 3. The Linux runner, and secrets

After [Gitea's first setup](2_first_setup.md). The runner on debian takes the workflow's
`ubuntu-latest` jobs: Linux's builds, regression and coverage, every ESP32 env and codegen.
Windows: [4_windows_runner.md](4_windows_runner.md).

## How it runs

`gitea-runner` is a second container in `compose.yaml`, act_runner 0.6.1, configured by
`runner.yaml`. It starts each job in a container of its own, through the host's Docker socket,
from the image its label names: `sr-ci-ubuntu`, which `deploy.sh` builds on debian from
`job-ubuntu.Dockerfile`, Gitea's `runner-images:ubuntu-latest` (1.7 GB) with the packages the
Linux job installs, so that its apt-get step skips. A package added to that step goes in the
Dockerfile too. Three jobs at once: in containers, the ESP32 builds don't meet PlatformIO's shared-package
race (`platforms/esp32/AGENTS.md`).

The `esp_idf` job starts a second container beside its own, through the same socket, from ESP-IDF's
image (`tools/check/esp_idf.sh`). The image takes 9 GB of debian's disk, and a new version doesn't
remove the last one: `docker rmi espressif/idf:<version>`. Its ccache is the volume
`sr-ccache-esp-idf`.

Three settings in `runner.yaml` that it doesn't work without:

| Setting | Why |
|---|---|
| `container.network: gitea_default` | jobs on the same Docker network as Gitea and the runner, so that they reach the runner's cache server, which `actions/cache` uses |
| `container.options: --add-host=debian.local:host-gateway` | jobs check out from Gitea's `ROOT_URL`, `http://debian.local:3000`, and containers don't resolve `.local` names: this maps the name to the host |
| `cache.dir: /data/cache` | the cache in `~/gitea/runner/cache`, kept between runs: the ESP32 job's PlatformIO toolchains (1.8 GB) come from it, 2 min 45 s instead of 4 min 35 s |

## Registering it

A runner joins Gitea once, with a registration token, and keeps its own credentials after that.

1. In Gitea: **sr_backbuffer → Settings → Actions → Runners → Create new runner**, copy the
   registration token.
2. On debian, write it to `~/gitea/.env`, where `compose.yaml` reads it. `read -s` takes it
   without showing it or keeping it in the shell's history:

   ```bash
   read -rs RUNNER_TOKEN && printf 'RUNNER_TOKEN=%s\n' "$RUNNER_TOKEN" > ~/gitea/.env && chmod 600 ~/gitea/.env && unset RUNNER_TOKEN
   ```

3. From the Mac, `tools/ci/deploy.sh`. The runner registers on starting and writes
   `~/gitea/runner/.runner`, its credentials.
4. **Settings → Actions → Runners** lists it, online. Delete `~/gitea/.env`: the token isn't
   needed again.

Jobs queued before a runner existed start as soon as it registers.

## Secrets

What exists, where it lives, and who handles it. Sessions never create, read or pass any of
these values: they ask, and you do it.

| Secret | Where | Made by | If it leaks |
|---|---|---|---|
| Gitea admin password | your password manager | you, on the install page | change it under **Settings → Account** |
| The Mac's SSH key | `~/.ssh/` on the Mac, one of its own for each Mac; its public half in Gitea | already there | remove the key in Gitea's **SSH / GPG Keys**, add and verify a new one ([2_first_setup.md](2_first_setup.md)) |
| `tools/ci.py`'s API token, repository: Read and Write | the Mac's keychain, item `gitea-local` | you, in **Settings → Applications** | delete it there; it can push and rerun jobs, nothing outside the repository |
| Runner registration token | `~/gitea/.env` on debian, briefly; deleted after | you, in **Settings → Actions → Runners** | **Reset registration token** on that page; runners already registered keep working |
| A runner's credentials | `~/gitea/runner/.runner` on debian, `C:\act_runner\.runner` on the VM | the runner, when it registers | delete the runner in **Settings → Actions → Runners** and register it again |
| GitHub credentials | the Mac only | you | nothing on debian or the VM holds any |

Rules that keep it that way:

- Nothing secret goes into the repository, a command line (other users see it in `ps`), a URL or
  a log. Tokens are typed or pasted at a prompt that doesn't echo them.
- The API token has the least it needs: read access to repositories. Anything that changes
  Gitea (registering a runner, cancelling a run, settings) is done in the browser.
- Jobs get no secrets. If one ever needs one (a signing key, say), it goes in Gitea's
  **Settings → Actions → Secrets**, which jobs read as `${{ secrets.NAME }}` and logs mask.
- Jobs on debian run in containers but can reach the Docker socket through the runner, which
  amounts to root on debian: only run workflows from this repository, whose changes you've seen.

## Checking it

From any checkout:

```bash
tools/ci.py
```

It pushes the working tree as `wip/<checkout>`, then prints a line per job as it ends and a
failed job's output up to the step that failed. A clean tree takes about 6 minutes (`linux` is
mostly coverage), a failed build under 2.
