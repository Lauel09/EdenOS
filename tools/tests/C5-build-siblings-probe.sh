#!/bin/sh
# C5: build the guest-side sibling-SPI probe against the PRIVATE SDK.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
CC=$TC/usr/bin/clang
mkdir -p "$BUILD/sysroot/usr/bin"

"$CC" -O0 -fblocks -std=gnu17 --sysroot="$SDK" -mmacos-version-min=12.0 \
    -Wno-availability -Wno-unguarded-availability-new \
    -Dtask_read_t=mach_port_t \
    -o "$BUILD/sysroot/usr/bin/c5sib" "$HERE/C5-siblings-probe.c" \
    -L"$SDK/usr/lib" -lSystem -Wl,-flat_namespace -undefined dynamic_lookup

echo "C5-build-siblings-probe: OK"
