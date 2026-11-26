# Sourced by coverage.sh and regression.sh: the configurations and how to build the check
# driver (check.cpp) in one.

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
all_configurations=$(sed -e '/^#/d' -e '/^$/d' -e 's/ .*//' "$here/configurations.txt" | tr '\n' ' ')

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

# check_build OUT CONFIGURATION ROOT CC CXX [FLAGS...]: builds OUT/check in CONFIGURATION, with
# FLAGS, from the library and scenes (lib/, apps/) in ROOT: the repo's, or another revision's.
check_build()
{
    local out=$1 configuration=$2 root=$3 cc=$4 cxx=$5
    shift 5
    local defines shared common source
    defines=$(flags_of "$configuration") || return 1
    shared=$(sed -e '/^#/d' -e '/^$/d' -e "s|^-Ilib/|-I$root/lib/|" -e "s|^-Iapps/|-I$root/apps/|" -e "s|^-I\([^/]\)|-I$repo/\1|" "$repo/platforms/desktop/build_flags.txt")
    common="$* -pthread $shared $defines"
    rm -rf "$out"
    mkdir -p "$out"
    for source in "$root"/apps/demo/*.c "$root/lib/nuklear/nuklear_backbuffer.c" "$repo/external/Nuklear-4.13.4/demo/demo.c" \
        "$here/platform_host.c" "$repo/platforms/posix/platform_posix.c"; do
        "$cc" -std=gnu99 -c $common -o "$out/$(basename "$source" .c).o" "$source" || return 1
    done
    "$cxx" -std=c++14 -c $common -o "$out/check.o" "$here/check.cpp" || return 1
    "$cxx" $* -pthread -o "$out/check" "$out"/*.o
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
