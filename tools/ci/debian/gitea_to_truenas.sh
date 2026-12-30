#!/bin/sh
# Brings the copy of Gitea's data folder (~/gitea/data) on TrueNAS up to date, whose ZFS snapshots
# keep the older ones: a night costs what changed, where a gitea dump repeats every LFS object. Run
# nightly by gitea_to_truenas.timer; deploy.sh copies it to ~/gitea on debian. Setting TrueNAS up
# and restoring: 1_server.md.
#
#   gitea_to_truenas.sh [DESTINATION]     an rsync destination, such as a folder to try it on
set -eu
to=${1:-gbackup@truenas.local:gitea}
data=$HOME/gitea/data
export RSYNC_RSH='ssh -o BatchMode=yes'

# SQLite's own backup, as a copy of the file could catch a write halfway. It is taken before the
# files are, so that they have all that it names.
docker exec -u git gitea sqlite3 -cmd '.timeout 60000' /data/gitea/gitea.db \
    '.backup /data/gitea/tmp/backup.db'

# Without what Gitea makes again when it starts, and root's /ssh (the container's host keys).
# 24 is a file that Gitea deleted meanwhile.
rsync -a --delete --stats --exclude=/ssh --exclude='/gitea/gitea.db*' --exclude=/gitea/indexers \
    --exclude=/gitea/queues --exclude=/gitea/sessions --exclude=/gitea/tmp \
    "$data/" "$to/" || [ $? -eq 24 ]

# In place, so that a snapshot shares the pages that didn't change.
rsync -a --inplace "$data/gitea/tmp/backup.db" "$to/gitea/gitea.db"
rm "$data/gitea/tmp/backup.db"
