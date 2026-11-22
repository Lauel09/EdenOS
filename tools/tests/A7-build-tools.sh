#!/bin/sh
# A7: build the guest-side os_log probe into the PRIVATE sysroot only.  The
# probe is Z5-oslog.c (an unmodified-SDK os_log ABI exercise); rebuilding it is
# needed because the first full build did not stage it.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
CC=$TC/usr/bin/clang
mkdir -p "$BUILD/sysroot/usr/bin"

"$CC" -O2 -std=gnu17 --sysroot="$SDK" -mmacos-version-min=10.15 \
    -F"$SDK/System/Library/Frameworks" \
    -o "$BUILD/sysroot/usr/bin/z5oslog" "$HERE/Z5-oslog.c" \
    -lSystem -Wl,-flat_namespace -undefined dynamic_lookup

echo "A7-build-tools: OK"
