#!/bin/sh
# The app Zed's tasks build (tasks.json): the folder in apps/ that holds the open file, or the
# test app (demo) when the open file is anywhere else, apps/content included.
#   .zed/app.sh DIR                 prints the app's name; DIR is the open file's folder,
#                                   relative to the repository (${ZED_RELATIVE_DIR:.})
#   .zed/app.sh DIR --lldb debug    also writes platforms/macos/build/debug/zed-app.lldb, the
#                                   LLDB command that makes that app's debug build the target,
#                                   which debug.json runs. Not a symlink: LLDB would launch the
#                                   link's path, and the app takes its name from it.
set -e
case $1 in
    apps/content|apps/content/*) app=demo ;;
    apps/*) app=${1#apps/}; app=${app%%/*} ;;
    *) app=demo ;;
esac
if [ "$2" = --lldb ]; then
    target=$app
    [ "$app" = demo ] && target=backbuffer
    build=$(cd "$(dirname "$0")/.." && pwd)/platforms/macos/build/$3
    mkdir -p "$build"
    echo "target create \"$build/$target.app/Contents/MacOS/$target\"" > "$build/zed-app.lldb"
fi
echo "$app"
