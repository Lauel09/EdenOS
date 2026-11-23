#!/bin/sh
# B5: build the guest-side A5 confstr probe against the PRIVATE SDK/toolchain
# and stage it into the private sysroot.  Rebuilt libsystem_c.dylib (with the
# dirhelper wired in) is already installed there by B5-build-libsystem-c.sh.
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
    -o "$BUILD/sysroot/usr/bin/a5confstr" "$HERE/A5-confstr.c" \
    -lSystem -Wl,-flat_namespace -undefined dynamic_lookup

echo "B5-build-confstr: OK"
