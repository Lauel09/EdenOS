#!/bin/sh
# C4: build the host/guest parity probes into the private sysroot.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
mkdir -p "$BUILD/sysroot/usr/bin"

for p in feature qtn malloc; do
    "$TOOLS/clang" -O2 -std=gnu17 --sysroot="$SDK" -mmacos-version-min=10.15 \
        -o "$BUILD/sysroot/usr/bin/c4$p" "$HERE/C4-$p-probe.c" \
        -L"$SDK/usr/lib/system" -lSystem \
        -Wl,-flat_namespace -undefined dynamic_lookup
done
echo "C4-build-probes: OK"
