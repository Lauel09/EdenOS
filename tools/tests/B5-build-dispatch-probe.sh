#!/bin/sh
# B5: build the guest-side dispatch-ABI probe against the PRIVATE SDK and
# stage it into the private sysroot.  Source is shared with the host probe.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
CC=$TC/usr/bin/clang
mkdir -p "$BUILD/sysroot/usr/bin"

"$CC" -O2 -std=gnu17 --sysroot="$SDK" -mmacos-version-min=10.15 \
    -F"$SDK/System/Library/Frameworks" \
    -o "$BUILD/sysroot/usr/bin/b5dispatch" "$HERE/B5-dispatch-probe.c" \
    -L"$SDK/usr/lib/system" -ldispatch -lSystem \
    -Wl,-flat_namespace -undefined dynamic_lookup

echo "B5-build-dispatch-probe: OK"
