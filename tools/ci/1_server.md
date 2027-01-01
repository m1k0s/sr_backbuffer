# 1. Docker and Gitea on Linux

How the local origin and CI server was installed on debian.local (Debian 13), and how to do it
again there or on another Linux machine. Next: [first setup](2_first_setup.md).

## What runs where

```
 debian.local
   docker:  gitea          Gitea 28.4.0: web on :3000, git over SSH on :2222
            gitea-runner   act_runner 0.6.1, runs ubuntu-latest jobs (3_linux_runner.md)
   ~/gitea/
     compose.yaml          from tools/ci/compose.yaml (deploy.sh copies it)
     runner.yaml           from tools/ci/runner.yaml
     data/                 Gitea's repositories, database (SQLite), app.ini, CI logs
     runner/               the runner's registration (.runner) and its cache
```

Everything Gitea keeps is in `~/gitea/data`, on the home disk, owned by your user (uid 1000).
Not on a TrueNAS share: Gitea's SQLite database can corrupt over NFS. The containers are
disposable; the data folder is not.

## 1. Docker

Debian's own packages, nothing from outside its archive (needs your password):

```bash
sudo apt install -y docker.io docker-compose
```

```bash
sudo usermod -aG docker "$USER"
```

The group takes effect at your next login (a new ssh session is enough). Check:

```bash
docker version --format '{{.Server.Version}}' && docker compose version
```

**libvirt's VMs.** Docker and libvirt share the host's firewall. Docker sets the forwarding
policy to drop only when it has to switch IP forwarding on itself; libvirt already has, so the
Windows VM keeps its network. Check after installing Docker, or after changing its networking,
that the VM still reaches the internet:

```bash
ssh -J debian.local <user>@192.168.122.60 '(Test-NetConnection github.com -Port 443).TcpTestSucceeded'
```

## 2. Gitea

From a checkout on the Mac:

```bash
tools/ci/deploy.sh
```

It creates `~/gitea` on debian, copies `compose.yaml` and `runner.yaml` there, builds the jobs'
image (`job-ubuntu.Dockerfile`, as `sr-ci-ubuntu`) and runs `docker compose up -d`. Until the runner is registered ([3_linux_runner.md](3_linux_runner.md))
its container can't take jobs and may restart over and over: that is expected.

The settings `compose.yaml` gives Gitea, through environment variables:

| Setting | Why |
|---|---|
| `DB_TYPE=sqlite3` | one file, nothing else to run |
| `ROOT_URL=http://debian.local:3000/` | the address in links and in jobs' checkouts |
| `SSH_PORT=2222` | the container's SSH server; the host keeps port 22 |
| `DISABLE_REGISTRATION=true` | only the admin can add accounts |
| `actions ENABLED=true`, `DEFAULT_ACTIONS_URL=github` | Gitea Actions, with `uses: actions/...` fetched from github.com as on GitHub |
| `USER_UID=1000`, `USER_GID=1000` | the data belongs to your user, not root |

Check it answers:

```bash
curl -s http://debian.local:3000/api/v1/version
```

## Upgrading

Change the image's version in `compose.yaml` (check Gitea's release notes for migrations),
commit, and run `tools/ci/deploy.sh` again: it pulls the new image and recreates the container;
the data stays. The same goes for the runner's image. The jobs' image is rebuilt from the newest
base on every deploy.

## Moving it

Everything is in `~/gitea`. Stop it (`docker compose down` there), copy the folder, deploy on
the new machine with `CI_HOST=<host> tools/ci/deploy.sh`. For Gitea on TrueNAS SCALE's own app
later, use `gitea dump` instead, which writes one archive its restore reads.

## Backups

### Gitea's data

Automatic once deployed: a nightly `gitea dump` at 03:00 (`debian/gitea_dump.sh`, the systemd
user timer `gitea_dump.timer` that `deploy.sh` installs) into `~/gitea_backups` on debian, kept
14 days. The workflow `backup.yml` copies the newest to the Mac's `~/Backups/gitea` on the Mac
runner every 3 hours from 09:00 to 21:00, when the laptop is usually awake, and drops the Mac's
older one: a dump is 35 GB, and TrueNAS's snapshots have the older states. It has everything: the
database, repositories, CI logs, `app.ini`.

Check it: `ssh debian.local 'ls -lh gitea_backups; journalctl --user -u gitea_dump -n 3'`,
`ls -lh ~/Backups/gitea`.

### The copy on TrueNAS

Every night at 03:30, `debian/gitea_to_truenas.sh` (`gitea_to_truenas.timer`, which `deploy.sh`
installs too) brings a copy of `~/gitea/data` on TrueNAS up to date with rsync over SSH, the
database through SQLite's own backup. It is a folder, not a dump, as ZFS snapshots of it cost only
what changed; a dump repeats every LFS object, which never change. debian logs in as a user of
TrueNAS that owns only its home there and can't delete the snapshots, so nothing that goes wrong on
debian loses the older copies. `backup.yml` fails when the last night's dump or copy did.

Set up once, in the web interface of TrueNAS CORE:

1. Storage, Pools, the pool's menu, Add Dataset: name `gitea_backup`.
2. Accounts, Users, Add: username `gbackup` (CORE refuses `gitea_backup` as too long), Disable
   Password `Yes`, Home Directory the dataset (`/mnt/<pool>/gitea_backup`, where CORE makes the
   home, `gbackup`), its permissions the user's alone (700, as `app.ini` holds Gitea's secrets),
   Shell `sh`, Samba Authentication off, and SSH Public Key what this prints:

   ```bash
   ssh debian.local cat .ssh/id_ed25519.pub
   ```

3. Services: SSH on, and started automatically.
4. Tasks, Periodic Snapshot Tasks, Add: the dataset, daily at 05:00, kept 3 months.

Then give debian TrueNAS's host key, from the Mac, which knows it, and make the first copy:

```bash
ssh-keygen -F truenas.local | grep -v '^#' | ssh debian.local 'cat >> .ssh/known_hosts'
```

```bash
ssh debian.local 'systemctl --user start gitea_to_truenas; journalctl --user -u gitea_to_truenas -n 20'
```

Check it: `ssh debian.local 'journalctl --user -u gitea_to_truenas -n 20; ssh gbackup@truenas.local ls ../.zfs/snapshot'`.

### GitHub's issues

`backup.yml`'s other job, `issues`, runs `tools/issues.py export` on the Mac runner, with your `gh`
login, and commits what changed to the branch `backup/github_issues` on the local Gitea: every
issue with its comments, status and relationships, the labels and the milestones, as JSON. Its
history keeps what was edited or deleted on GitHub since. Don't push it to GitHub. The branch
`backup/issues` is the old tracker's, frozen on 2026-12-14, when the issues moved to GitHub.

Check it: `git fetch local`, then `git log -3 --stat local/backup/github_issues`. To find something
deleted, an issue, then a comment by some of its text:

```bash
git log --diff-filter=D --name-only local/backup/github_issues -- issues
git log -p -S'some of its text' local/backup/github_issues -- issues
```

### Restoring a dump

On debian (or a new machine, after `tools/ci/deploy.sh` there, with a dump copied from the Mac
into `~/gitea_backups`). This replaces Gitea's data:

```bash
cd ~/gitea && docker compose down && mkdir restore && cd restore && unzip -q ~/gitea_backups/gitea-dump-<date>.zip
```

```bash
rm -rf ../data/gitea ../data/git && mkdir -p ../data/gitea/conf ../data/git && mv data/lfs ../data/git/ && mv data/* ../data/gitea/ && mv app.ini ../data/gitea/conf/ && mv repos ../data/git/repositories
```

The dump's `data/` holds a copy of the database taken while Gitea ran; rebuild it from the dump's
SQL, which is consistent, in one transaction (each of its 200,000 rows would wait for the disk):

```bash
rm ../data/gitea/gitea.db && docker run --rm --user 1000:1000 --entrypoint sh -v ~/gitea/data:/data -v "$PWD":/r gitea/gitea:28.4.0 -c '(echo "BEGIN;"; cat /r/gitea-db.sql; echo "COMMIT;") | sqlite3 /data/gitea/gitea.db'
```

```bash
cd .. && rm -rf restore && docker compose up -d && docker exec -u git gitea gitea admin regenerate hooks
```

Use the image version of `compose.yaml` at the time of the dump. The runners keep their
registrations, as these are in the database.

### Restoring from TrueNAS

On debian, or a new machine as above whose SSH key TrueNAS's `gbackup` has. This replaces
Gitea's data with the last copy, or with an older one from
`gbackup@truenas.local:../.zfs/snapshot/<name>/gbackup/gitea/`:

```bash
cd ~/gitea && docker compose down && rsync -a --delete --exclude=/ssh gbackup@truenas.local:gitea/ data/
```

```bash
docker compose up -d && docker exec -u git gitea gitea admin regenerate hooks
```

The image version is the one at the time of the copy, as for a dump.
