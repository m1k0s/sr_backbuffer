#!/bin/bash
# Copies compose.yaml and runner.yaml to ~/gitea on debian and starts (or updates) what they
# describe there:
#
#   tools/ci/deploy.sh
#
# Needs Docker and the compose plugin on debian, with the user in the docker group. Changing an
# image's version here and deploying again upgrades it; the data in ~/gitea/data stays.
set -e
here=$(cd "$(dirname "$0")" && pwd)
host=${CI_HOST:-debian.local}
ssh -o BatchMode=yes "$host" 'mkdir -p gitea/data gitea/runner'
rsync -a "$here/compose.yaml" "$here/runner.yaml" "$host:gitea/"
ssh -o BatchMode=yes "$host" 'cd gitea && docker compose up -d && docker compose ps'
