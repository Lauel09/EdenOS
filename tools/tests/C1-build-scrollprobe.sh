#!/bin/sh
# C1: cross-build the first-responder scroll probe for the guest sysroot.
# The SDK's AppKit/NSEvent.h is a world-time copy, so prepend a temp include
# dir holding the source NSEvent.h (with the 10.7 scroll API) for this probe.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
INC=$TMP/C1-scroll-incl/AppKit
mkdir -p "$INC"
cp -f "$ROOT/Frameworks/AppKit/NSEvent.subproj/NSEvent.h" "$INC/NSEvent.h"

"$TOOLS/clang" -c -fobjc-exceptions -fobjc-arc -g -mmacos-version-min=10.15 \
  --sysroot=$SDK -I$TMP/C1-scroll-incl -I$ROOT/Frameworks \
  -o "$TMP/C1-scrollprobe.o" "$ROOT/tools/tests/C1-scrollprobe.m"
"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot=$SDK --ld-path=$TOOLS/ld64 \
  -F$SYSROOT/System/Library/Frameworks \
  -o "$SYSROOT/usr/local/bin/C1-scrollprobe" "$TMP/C1-scrollprobe.o" \
  -framework Foundation -framework AppKit -framework CoreFoundation -lSystem
echo "C1: C1-scrollprobe built"
