#!/bin/sh
# E5 leg 1: cross-build the IOPlatformUUID IORegistry probe into the sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot

"$TOOLS/clang" -w -O0 -x c -mmacos-version-min=10.15 --sysroot="$SDK" \
    -F"$SDK/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/E5-uuidprobe" "$ROOT/tools/tests/E5-uuidprobe.c" \
    -framework IOKit -framework CoreFoundation -lSystem
chmod 755 "$SYSROOT/usr/local/bin/E5-uuidprobe"
