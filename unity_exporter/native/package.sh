#!/bin/bash
# Builds the Unity package's libraries (build.sh) and packs it with them into one file, which a project
# can use without a checkout of this repository: Window > Package Manager > + > Add package from
# tarball..., or its path in Packages/manifest.json, as a checkout's.
#
#   unity_exporter/native/package.sh [--remote] [--sign ORGANISATION] [FILE.tgz]
#
# By default the file is build/<the package's name>-<its version>.tgz, here. It has the libraries of the
# system that this runs on alone, or with --remote (build.sh), as a release's does, those of all three. The
# source for iOS, Android and the Web is in both.
#
# --sign, on a Mac, opens Unity to pack and sign it for one of your Unity organisations, by its ID
# (cloud.unity.com), as the account that Unity Hub is signed in to: without it, Unity's Package Manager
# warns of the package from 6000.3 on. The file then names the organisation. It takes 6000.3 or later, the
# newest here (SignPackage.cs).
set -e
cd "$(dirname "$0")/../.."
native=unity_exporter/native
field() { sed -n "s/^  \"$1\": \"\\(.*\\)\",*\$/\\1/p" unity_exporter/package/package.json; }
remote=
organisation=
while [ $# -gt 0 ]; do
    case $1 in
        --remote) remote=--remote ;;
        --sign) organisation=${2?--sign needs an organisation\'s ID}; shift ;;
        -*) echo "usage: $native/package.sh [--remote] [--sign ORGANISATION] [FILE.tgz]" >&2; exit 2 ;;
        *) break ;;
    esac
    shift
done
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
# A test of ours, which the exporter doesn't use.
rm $stage/package/Editor/ExportTest.cs{,.meta}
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
if [ -n "$organisation" ]; then
    # Outside the repository: in it, Unity writes the checkout's remote and commit into package.json.
    signed=$(mktemp -d)
    trap 'rm -rf "$signed"' EXIT
    mv $stage/package "$signed/"
    mkdir "$signed/files"
    unity_exporter/run_in_unity.sh -w -s 120 SignPackage.Run $native/SignPackage.cs -- \
        -folder "$signed/package" -target "$signed" -organisation "$organisation" >&2
    # The signature is for these very files, so nothing may be missing from them or change after it.
    tar -xzf "$signed"/*.tgz -C "$signed/files"
    if [ ! -s "$signed/files/package/.attestation.p7m" ]; then
        echo "package.sh: Unity packed it without a signature" >&2
        exit 1
    fi
    diff -r -x .attestation.p7m "$signed/package" "$signed/files/package" >&2 || { echo "package.sh: Unity packed other files" >&2; exit 1; }
    mv "$signed"/*.tgz "$file"
else
    COPYFILE_DISABLE=1 tar -czf "$file" -C $stage package
fi
rm -rf $stage
echo "$file"
