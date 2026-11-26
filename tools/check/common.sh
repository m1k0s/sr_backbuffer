# Sourced by coverage.sh and regression.sh: the configurations and how to build the check
# driver (check.cpp) in one.

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
all_configurations="macos esp32 pixel888 rasterizer0 rasterizer2 profile"

# The defines of each configuration.
flags_of()
{
    case $1 in
        macos) echo "-DSR_PIXEL_565 -DMESH_3D_PERSPECTIVE_CORRECTION=1" ;;
        esp32) echo "-DSR_PIXEL_565_SWAP16 -DMESH_3D_PERSPECTIVE_CORRECTION=0" ;;
        pixel888) echo "-DSR_PIXEL_888" ;;
        rasterizer0) echo "-DSR_PIXEL_565 -DSR_TRIANGLE_RASTERIZER=0" ;;
        rasterizer2) echo "-DSR_PIXEL_565 -DSR_TRIANGLE_RASTERIZER=2" ;;
        profile) echo "-DSR_PIXEL_565_SWAP16 -DMESH_3D_PERSPECTIVE_CORRECTION=0 -DMESH_3D_PROFILE=1 -DMESH_3D_PROFILE_COUNTERS=1" ;;
        *) echo "unknown configuration: $1" >&2; return 1 ;;
    esac
}

# check_build OUT CONFIGURATION LIB CC CXX [FLAGS...]: builds OUT/check in CONFIGURATION, with
# FLAGS, from the library folders in LIB (the repo's lib, or another revision's).
check_build()
{
    local out=$1 configuration=$2 lib=$3 cc=$4 cxx=$5
    shift 5
    local defines shared common source
    defines=$(flags_of "$configuration") || return 1
    shared=$(sed -e '/^#/d' -e '/^$/d' -e "s|^-Ilib/|-I$lib/|" -e "s|^-I\([^/]\)|-I$repo/\1|" "$repo/platforms/desktop/build_flags.txt")
    common="$* -pthread $shared $defines"
    rm -rf "$out"
    mkdir -p "$out"
    for source in "$repo"/apps/demo/*.c "$lib/nuklear/nuklear_backbuffer.c" "$repo/external/Nuklear-4.13.4/demo/demo.c" \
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
