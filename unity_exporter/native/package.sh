#!/bin/bash
# Builds the Unity package's libraries (build.sh) and packs it with them into one file, which a project
# can use without a checkout of this repository: Window > Package Manager > + > Add package from
# tarball..., or its path in Packages/manifest.json, as a checkout's.
#
#   unity_exporter/native/package.sh [--remote] [FILE.tgz]
#
# By default the file is build/<the package's name>-<its version>.tgz, here. It has the libraries of the
# system that this runs on alone, or with --remote (build.sh), as a release's does, those of all three. The
# source for iOS, Android and the Web is in both.
set -e
cd "$(dirname "$0")/../.."
native=unity_exporter/native
field() { sed -n "s/^ *\"$1\": \"\\(.*\\)\",*\$/\\1/p" unity_exporter/package/package.json; }
remote=
if [ "$1" = --remote ]; then
    remote=--remote
    shift
fi
file=${1:-$native/build/$(field name)-$(field version).tgz}
$native/build.sh $remote
# As npm packs one: all of it in a folder called package.
stage=$native/build/stage
rm -rf $stage
mkdir -p $stage
cp -R unity_exporter/package $stage/
for system in Darwin:dylib Linux:so Windows:dll; do
    if [ -n "$remote" ] || [ "$(uname)" = "${system%:*}" ]; then continue; fi
    # Built for a check, maybe of older sources.
    rm -f $stage/package/Native~/*."${system#*:}" $stage/package/Runtime/Plugins/*."${system#*:}" $stage/package/Runtime/Plugins/*."${system#*:}".meta
done
# Unity shows the Markdown files of Documentation~ as the package's.
mkdir -p $stage/package/Documentation~
cp unity_exporter/README.md $stage/package/Documentation~/
cp LICENSE $stage/package/Documentation~/LICENSE.md
find $stage -name .DS_Store -delete
# Unity can't write into a package that came in one file, so it leaves out what has no .meta file.
missing=$(cd $stage/package && find . -mindepth 1 -name '*~' -prune -o ! -name '*.meta' -print | while read -r asset; do
    [ -e "$asset.meta" ] || echo "$asset"
done)
if [ -n "$missing" ]; then
    printf 'package.sh: no .meta file beside these, so Unity would leave them out:\n%s\n' "$missing" >&2
    exit 1
fi
COPYFILE_DISABLE=1 tar -czf "$file" -C $stage package
rm -rf $stage
echo "$file"
