#!/bin/sh
# E2: cross-build the userland kext loader into the guest sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot

"$TOOLS/clang" -w -O0 -x c -mmacos-version-min=10.15 --sysroot="$SDK" \
    -F"$SDK/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/E2-kextload" "$ROOT/tools/tests/E2-kextload.c" \
    -framework IOKit -framework CoreFoundation -L"$SDK/usr/lib" -lSystem
chmod 755 "$SYSROOT/usr/local/bin/E2-kextload"
echo "E2-build-kextload: staged /usr/local/bin/E2-kextload"
