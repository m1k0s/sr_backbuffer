#!/bin/sh
# Builds a macOS app:
#   platforms/macos/build.sh [debug|release] [app] [-j N] [--trace | --tracy DIR] [compiler flags...]   (-h: usage)
# (release by default) into platforms/macos/build/<configuration>/<app>.app, e.g.
# build.sh debug -DTEST_NUKLEAR=1. The app is a folder in apps/, the test app (demo, whose app
# is backbuffer.app) by default. tools/build/build.c does the work (its top says how): it needs
# only the Command Line Tools. SR_SIGN names the signing identity ("Apple Development" by
# default, - for an ad hoc signature, none to sign nothing); SR_JOBS or -j the compiles at once.
# CFLAGS in the environment adds flags before those given.
here=$(cd "$(dirname "$0")" && pwd)
build=$("$here/../../tools/build/bootstrap.sh") || exit 1
exec "$build" macos "$@"
