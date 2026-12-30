# For check.sh and check_player.sh, which source it with $here this folder: the Unity editors on this Mac.
editors=/Applications/Unity/Hub/Editor      # where Unity Hub installs them

# The versions installed that the package supports, by the "unity" of its package.json, one a line from
# the oldest on.
supported_versions()
{
    local first
    first=$(sed -n 's/^ *"unity": "\(.*\)",*$/\1/p' "$here/package/package.json")
    { echo "$first"; /bin/ls "$editors" 2> /dev/null; } | sort -V | awk -v first="$first" 'found; $0 == first { found = 1 }'
}
