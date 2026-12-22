# 6. Runs on debian's boards

After [the Mac runner](5_mac_runner.md). A second runner on debian, `debian-hw`, flashes a board
plugged into debian with a build of the test app, reads what it prints off its serial port
(`tools/board.py`), and flashes the normal build back: one run of the perf suite
(`apps/demo/tests_perf.c`), or any build's output, such as its stack use.

## Running it

From a checkout, on its working tree, uncommitted:

```bash
tools/ci.py --perf T-Display-S3-AMOLED-touch
tools/ci.py --perf T-Display-S3-AMOLED-touch --flags "-DINCLUDE_MAIN -DINCLUDE_CANVAS -DINCLUDE_OVERVIEW"
tools/ci.py --board T-Display-S3-AMOLED-touch --flags "-DREPORT_STACK=1 -DTEST_3D_SCENE=1" --grep '^stack:' --seconds 20
```

It pushes to `board/<env>/<checkout>`, which starts `.github/workflows/board.yml`, and prints
`tools/board.py`'s output when the job ends: about 2 minutes for a perf run, 1 for 20 seconds of
output. The arguments after the env are `board.py`'s (`--flags`, `--grep`, `--seconds` and the
rest; see its header). They go in the pushed commit's message as a `Board-Args:` trailer, so a
branch pushed to `board/<env>/<anything>` or `perf/<env>/<anything>` by hand takes them the same
way, and is a perf run without one. Or in Gitea: **Actions → board → Run workflow**, a perf run
with a branch, the board's env and extra build flags. The output is in the job's log and its
artifact (`board-<env>`), on the run's page.

The boards on debian: `T-Display-S3-AMOLED-touch`, the one every timing in the notes was made
on, `T-Display-S3`, `T-Display-S3-AMOLED-V1` and `Waveshare-S3-Touch-AMOLED-V2-b` (a second
Waveshare V2, whose env extends `Waveshare-S3-Touch-AMOLED` in `platformio_local.ini` alone).
Any other env is refused before anything is flashed. Compare two runs of the same suite on the
same board, as before: a board repeats to a fraction of a percent (the AMOLED V1's Nuklear
demo: 1599.82 µs, then 1598.98), but two boards of one kind needn't agree (the touch's: 1554.10).

`tools/board.py <env> ...` does the same on a board plugged into the Mac, with `--keep` to leave
the build on it and `--read` to read it without flashing: it finds the board by its serial
number in `platformio_local.ini` and opens the port without resetting it.

## How it runs

```
 debian.local
   ~/act_runner_hw/
     act_runner              0.6.1, copied out of the gitea/act_runner image
     config.yaml             from tools/ci/runner-esp32.yaml, HOME filled in
     platformio_local.ini    the ports of the boards plugged in (not committed)
     .runner                 its credentials
   ~/.config/systemd/user/act_runner_hw.service   from tools/ci/debian/
```

Jobs run on debian itself (label `esp32-hw`, host mode), as you, with PlatformIO's own install
(`~/.platformio`), one at a time: two `pio run`s at once can fail each other. The workflow:

1. checks the env is a board pinned in the runner's `platformio_local.ini` (PlatformIO would
   guess another board's port and flash it) and copies that file into the checkout;
2. `tools/board.py` builds and flashes with the commit's `Board-Args:` (`--perf` without them),
   and reads the output;
3. uploads it (`upload-artifact@v3`: v4 refuses any server but github.com);
4. flashes the normal build back, whatever failed before, once a board was chosen.

## Setting it up

Needs your password on debian: the serial ports, Node.js (`actions/checkout` and
`upload-artifact` run on it), and user services that run without a login:

```bash
sudo usermod -aG dialout "$USER"
sudo apt install -y nodejs
sudo loginctl enable-linger "$USER"
```

Then, from the Mac (the binary comes out of the image the debian runner already uses):

```bash
ssh debian.local 'mkdir -p ~/act_runner_hw && id=$(docker create gitea/act_runner:0.6.1) && docker cp -q $id:/usr/local/bin/act_runner ~/act_runner_hw/act_runner; docker rm -f $id'
scp tools/ci/runner-esp32.yaml debian.local:act_runner_hw/config.yaml.in
scp tools/ci/debian/act_runner_hw.service debian.local:.config/systemd/user/
ssh debian.local 'cd ~/act_runner_hw && sed "s|HOME|$HOME|g" config.yaml.in > config.yaml && rm config.yaml.in'
```

and on debian, `~/act_runner_hw/platformio_local.ini`: the `[env:...]` sections of the boards
plugged in, copied from the main `platformio_local.ini`.

Register it, in a new login (so that `dialout` applies), with a token from **sr_backbuffer →
Settings → Actions → Runners → Create new runner**:

```bash
cd ~/act_runner_hw && ./act_runner register --config config.yaml
```

| Prompt | Answer |
|---|---|
| Instance URL | `http://localhost:3000`: act_runner is a static Go program and asks DNS for names, which doesn't know `debian.local`; on the same machine it needs no name |
| Token | paste it |
| Name | `debian-hw` |
| Labels | leave empty: it takes `esp32-hw:host` from the config |

Start it:

```bash
systemctl --user daemon-reload && systemctl --user enable --now act_runner_hw
```

`journalctl --user -u act_runner_hw` should say `declare successfully`. Its groups must include
dialout (`grep Groups /proc/$(systemctl --user show -p MainPID --value act_runner_hw)/status`
lists 20): services take their groups from the user's systemd manager, which a new login may
not restart.

## A board moved

Plug it in, add its `[env:...]` to `~/act_runner_hw/platformio_local.ini`, and add the env to
the `options` of `board.yml`'s `env` input. A board unplugged: remove both.
