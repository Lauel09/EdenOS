#!/bin/sh
# A5: install the per-user /var/folders helper and the confstr probe into this
# worktree's PRIVATE build clone (never $RT/build).  Foreground only.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk
TC=$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
CC=$TC/usr/bin/clang

mkdir -p "$BUILD/sysroot/usr/libexec" "$BUILD/sysroot/usr/bin"
"$CC" -O2 -std=gnu17 --sysroot="$SDK" -mmacos-version-min=10.15 \
    -o "$BUILD/sysroot/usr/libexec/eden-userdirs" "$ROOT/BSD/libexec/eden-userdirs.c" -lSystem
chmod 0555 "$BUILD/sysroot/usr/libexec/eden-userdirs"

"$CC" -O2 -std=gnu17 --sysroot="$SDK" -mmacos-version-min=10.15 \
    -o "$BUILD/sysroot/usr/bin/a5confstr" "$HERE/A5-confstr.c" -lSystem

echo "A5-build-userdirs: OK"
