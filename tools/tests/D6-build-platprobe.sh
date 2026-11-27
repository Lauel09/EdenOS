#!/bin/sh
# D6 leg 2: cross-build the platform IORegistry facts probe into the sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot

"$TOOLS/clang" -w -O0 -x c -mmacos-version-min=10.15 --sysroot="$SDK" \
    -F"$SDK/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/D6-platprobe" "$ROOT/tools/tests/D6-platprobe.c" \
    -framework IOKit -framework CoreFoundation -lSystem
chmod 755 "$SYSROOT/usr/local/bin/D6-platprobe"
