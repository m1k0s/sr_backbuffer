#!/bin/bash
# Fails, naming them, if an app's resources/ holds files that git doesn't track, ignored ones
# included. Builds copy the whole folder, so a pack left there to look at changes what
# pack_viewer draws, and with it the examples' golden hashes, and can be too big for a board.
# tools/precommit.sh and regression.sh run this before they build. SR_STRAY_RESOURCES=1 lets
# the files through. A tree without git's history, such as a copy, passes.
[ -z "$SR_STRAY_RESOURCES" ] || exit 0
cd "$(dirname "$0")/../.." || exit 1
stray=$(git -c core.quotePath=false ls-files --others -- 'apps/*/resources/*' 2>/dev/null | grep -v '\.DS_Store$')
[ -n "$stray" ] || exit 0
{
    echo "files in an app's resources/ that git doesn't track, which every build would ship:"
    echo "$stray" | sed 's/^/  /'
    echo "move them out, or git add those that belong (SR_STRAY_RESOURCES=1 to go on with them)"
} >&2
exit 1
