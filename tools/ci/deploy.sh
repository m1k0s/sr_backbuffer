#!/bin/bash
# Copies compose.yaml and runner.yaml to ~/gitea on debian, builds the image of the runner's jobs
# (job-ubuntu.Dockerfile) and starts (or updates) what they describe there, and installs the
# nightly backups, a gitea dump (debian/gitea_dump.*) and a copy on TrueNAS
# (debian/gitea_to_truenas.*):
#
#   tools/ci/deploy.sh
#
# Needs Docker and the compose plugin on debian, with the user in the docker group. Changing an
# image's version here and deploying again upgrades it; the data in ~/gitea/data stays. The jobs'
# image is rebuilt from the newest base every time.
set -e
here=$(cd "$(dirname "$0")" && pwd)
host=${CI_HOST:-debian.local}
ssh -o BatchMode=yes "$host" 'mkdir -p gitea/data gitea/runner'
changed=$(rsync -ai "$here/compose.yaml" "$here/runner.yaml" "$host:gitea/")
ssh -o BatchMode=yes "$host" 'docker build --pull -q -t sr-ci-ubuntu -' < "$here/job-ubuntu.Dockerfile"
ssh -o BatchMode=yes "$host" 'cd gitea && docker compose up -d'
# The runner reads runner.yaml only when it starts, and compose doesn't see the file change.
if grep -q 'runner\.yaml' <<< "$changed"; then
    ssh -o BatchMode=yes "$host" 'cd gitea && docker compose restart runner'
fi
ssh -o BatchMode=yes "$host" 'cd gitea && docker compose ps'
# The nightly backups, as systemd user timers.
ssh -o BatchMode=yes "$host" 'mkdir -p .config/systemd/user'
rsync -a "$here"/debian/gitea_*.sh "$host:gitea/"
rsync -a "$here"/debian/gitea_*.service "$here"/debian/gitea_*.timer "$host:.config/systemd/user/"
ssh -o BatchMode=yes "$host" 'systemctl --user daemon-reload && systemctl --user enable --now gitea_dump.timer gitea_to_truenas.timer'
