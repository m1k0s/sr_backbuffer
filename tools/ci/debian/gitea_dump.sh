#!/bin/sh
# Writes a `gitea dump` of the running Gitea (its database, repositories, CI logs and settings,
# one zip that its restore reads) to ~/gitea_backups/gitea-dump-<date>.zip, and drops the dumps
# older than 14 days. Run nightly by gitea_dump.timer; deploy.sh copies it to ~/gitea on debian.
# The Mac keeps copies of its own (.github/workflows/backup.yml). Restoring: 1_server.md.
set -eu
backups=$HOME/gitea_backups
mkdir -p "$backups"
file=$backups/gitea-dump-$(date +%Y%m%d-%H%M).zip
# To stdout and renamed when complete, so a failed dump never looks like a good one.
docker exec -u git gitea gitea dump --file - --type zip > "$file.part"
mv "$file.part" "$file"
find "$backups" -name 'gitea-dump-*.zip' -mtime +14 -delete
find "$backups" -name '*.part' -delete
echo "$file: $(du -h "$file" | cut -f1)"
