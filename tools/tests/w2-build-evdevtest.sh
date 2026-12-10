#!/bin/sh
# Build the guest evdev test tool directly into the private sysroot.
#
# The top-level Makefile is not a W2-owned path, so we compile the tool here
# with the exact same command the Makefile recipe uses (see Makefile:
# ${SYSROOT_DIR}/usr/local/bin/evdevtest).  Keeping this under tools/tests/w2-*
# owns the whole path in W2's lane.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD="$ROOT/../build"
TOOLS="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
SDKROOT="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk"
SYSROOT="$BUILD/sysroot"
SRC="$ROOT/tools/tests/evdevtest.c"
DST="$SYSROOT/usr/local/bin/evdevtest"

mkdir -p "$(dirname "$DST")"
"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot="$SDKROOT" \
    -o "$DST" "$SRC"
echo "w2-build-evdevtest: built $DST"
