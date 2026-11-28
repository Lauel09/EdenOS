#!/bin/sh
# E2: cross-build the sync(2) helper into the guest sysroot (/usr/local/bin).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
"$TOOLS/clang" -w -O0 -mmacos-version-min=10.15 --sysroot="$SDK" \
    -o "$SYSROOT/usr/local/bin/E2-fsync" "$ROOT/tools/tests/E2-fsync.c" \
    -L"$SDK/usr/lib" -lSystem
chmod 755 "$SYSROOT/usr/local/bin/E2-fsync"
echo "E2-build-fsync: staged /usr/local/bin/E2-fsync"
