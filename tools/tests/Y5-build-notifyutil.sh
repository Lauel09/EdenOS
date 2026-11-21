#!/bin/sh
# Y5: build Apple's notifyutil(1) from source (no BSD Makefile exists) into
# the private sysroot so the notifyd round-trip gate can run in the guest.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
CC=$TC/usr/bin/clang

"$CC" -O2 -std=gnu17 --sysroot="$SDK" -mmacos-version-min=10.15 \
    -I"$ROOT/Libraries/Libsystem/libsystem_notify" \
    -I"$ROOT/Libraries/Libsystem/libsystem_c" \
    -F"$SDK/System/Library/Frameworks" \
    -o "$BUILD/sysroot/usr/bin/notifyutil" \
    "$ROOT/BSD/usr.bin/notifyutil/notifyutil.c" \
    -lSystem -Wl,-flat_namespace -undefined dynamic_lookup
echo "Y5-build-notifyutil: OK"
