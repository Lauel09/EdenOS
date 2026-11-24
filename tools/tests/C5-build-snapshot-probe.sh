#!/bin/sh
# C5: build the guest-side dyld introspection probe against the PRIVATE SDK
# and stage it into the private sysroot.  Source is shared with the host probe.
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
    -o "$BUILD/sysroot/usr/bin/c5snap" "$HERE/C5-snapshot-probe.c" \
    -L"$SDK/usr/lib" -lSystem -Wl,-flat_namespace -undefined dynamic_lookup

echo "C5-build-snapshot-probe: OK"
