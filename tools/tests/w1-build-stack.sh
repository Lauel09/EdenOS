#!/bin/sh
# W1: cross-build the two stacking gate apps into the private sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode

for n in 1 2; do
    "$TOOLS/clang" -c -fobjc-exceptions -fobjc-arc -g -mmacos-version-min=10.15 \
      --sysroot=$SDK -I$ROOT/Frameworks -o "$TMP/w1-stack$n.o" \
      "$ROOT/tools/tests/w1-stack$n.m"
    "$TOOLS/clang" -mmacos-version-min=10.15 --sysroot=$SDK --ld-path=$TOOLS/ld64 \
      -F$SYSROOT/System/Library/Frameworks \
      -o "$SYSROOT/usr/local/bin/w1-stack$n" "$TMP/w1-stack$n.o" \
      -framework Foundation -framework AppKit -framework CoreFoundation -lSystem
done
echo "W1: w1-stack1 and w1-stack2 built"
