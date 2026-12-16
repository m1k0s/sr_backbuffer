# Sourced by coverage.sh and regression.sh: the configurations and how to build the check
# driver (check.c) in them.

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
all_configurations=$(sed -e '/^#/d' -e '/^$/d' -e 's/ .*//' "$here/configurations.txt" | tr '\n' ' ')
all_examples=$(sed -e '/^#/d' -e '/^$/d' "$here/examples.txt" | tr '\n' ' ')

# The defines of each configuration (configurations.txt).
flags_of()
{
    local line
    line=$(sed -e '/^#/d' "$here/configurations.txt" | awk -v name="$1" '$1 == name')
    if [ -z "$line" ]; then
        echo "unknown configuration: $1" >&2
        return 1
    fi
    echo "${line#* }"
}

# check_build [--sanitize|--coverage] [--root ROOT] [--out BUILD] [NAME...]: builds the check
# driver in each configuration named, and the examples if examples is among the names, through
# tools/build's program (build.c's top says where they go and how). --root takes lib/ and apps/
# from another tree; --out builds into another folder.
check_build()
{
    local build
    build=$("$repo/tools/build/bootstrap.sh") && "$build" check "$@"
}

# wait_all PID...: waits for each, and fails if any did.
wait_all()
{
    local failed=0 pid
    for pid in "$@"; do
        wait "$pid" || failed=1
    done
    return $failed
}
