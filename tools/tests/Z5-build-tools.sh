#!/bin/sh
# Z5: build the guest-side probe tools (logger, notifyutil, os_log probe)
# into the PRIVATE sysroot only.  Mirrors Y5-build-{logger,notifyutil}.sh but
# targets the worktree's own build clone via $ROOT/../build.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
CC=$TC/usr/bin/clang
mkdir -p "$BUILD/sysroot/usr/bin"

"$CC" -O2 -std=gnu17 --sysroot="$SDK" -mmacos-version-min=10.15 \
    -o "$BUILD/sysroot/usr/bin/logger" "$HERE/Y5-logger.c" -lSystem

"$CC" -O2 -std=gnu17 --sysroot="$SDK" -mmacos-version-min=10.15 \
    -I"$ROOT/Libraries/Libsystem/libsystem_notify" \
    -I"$ROOT/Libraries/Libsystem/libsystem_c" \
    -F"$SDK/System/Library/Frameworks" \
    -o "$BUILD/sysroot/usr/bin/notifyutil" \
    "$ROOT/BSD/usr.bin/notifyutil/notifyutil.c" \
    -lSystem -Wl,-flat_namespace -undefined dynamic_lookup

"$CC" -O2 -std=gnu17 --sysroot="$SDK" -mmacos-version-min=10.15 \
    -F"$SDK/System/Library/Frameworks" \
    -o "$BUILD/sysroot/usr/bin/z5oslog" "$HERE/Z5-oslog.c" \
    -lSystem -Wl,-flat_namespace -undefined dynamic_lookup

echo "Z5-build-tools: OK"
