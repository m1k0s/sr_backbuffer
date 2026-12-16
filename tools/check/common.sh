# Sourced by coverage.sh and regression.sh: the configurations and how to build the check
# driver (check.c) in one.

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

# The cores to run jobs on.
jobs=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)

# check_build BUILD ROOT CC CXX "CONFIGURATION..." [FLAGS...]: builds BUILD/<configuration>/check
# in each configuration, with FLAGS, from the library and scenes (lib/, apps/) in ROOT: the
# repo's, or another revision's. Compiles what changed since the last build in BUILD, the
# configurations' files at the same time, through repo's check.mk: --compare sets repo to a
# revision's tree to build its own driver, which its own makefile knows how to build. With
# build_examples set (names from examples.txt), it also builds each of those examples with
# examples.c into BUILD/examples/<example>/<example>, in the esp32 configuration's defines.
check_build()
{
    local build=$1 root=$2 cc=$3 cxx=$4 configurations=$5 configuration shared defines
    shift 5
    local variables=("FLAGS=$*")
    if [ -n "$build_examples" ]; then
        variables+=("EXAMPLES=$build_examples" "EXAMPLE_DEFINES=$(flags_of esp32)")
    fi
    shared=$(sed -e '/^#/d' -e '/^$/d' -e "s|^-Ilib/|-I$root/lib/|" -e "s|^-Iapps/|-I$root/apps/|" -e "s|^-I\([^/]\)|-I$repo/\1|" "$repo/platforms/desktop/build_flags.txt" | tr '\n' ' ')
    for configuration in $configurations; do
        defines=$(flags_of "$configuration") || return 1
        variables+=("DEFINES_$configuration=$defines")
    done
    # Each command printed on a CI runner (CI set, as Actions does), only errors elsewhere.
    local silent=-s
    [ -z "$CI" ] || silent=
    make $silent --no-print-directory -j "$jobs" -f "$repo/tools/check/check.mk" REPO="$repo" ROOT="$root" BUILD="$build" \
        CC="$cc" CXX="$cxx" SHARED="$shared" CONFIGURATIONS="$configurations" "${variables[@]}"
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
