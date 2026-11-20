#!/bin/sh
# Build both W2 guest test tools directly into the private sysroot.
# (The top-level Makefile is not a W2-owned path; see w2-build-evdevtest.sh.)
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD="$ROOT/../build"
TOOLS="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
SDKROOT="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk"
SYSROOT="$BUILD/sysroot"

mkdir -p "$SYSROOT/usr/local/bin"
for name in evdevtest w2-evdev-qmp w2-evdev-stress; do
    "$TOOLS/clang" -mmacos-version-min=10.15 --sysroot="$SDKROOT" \
        -o "$SYSROOT/usr/local/bin/$name" "$ROOT/tools/tests/$name.c"
    echo "w2-build-tools: built $name"
done
