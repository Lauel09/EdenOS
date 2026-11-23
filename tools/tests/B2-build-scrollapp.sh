#!/bin/sh
# B2: cross-build the scroll-wheel probe for the guest sysroot.  The SDK's
# AppKit/NSEvent.h is a world-time copy, so prepend a temp include dir holding
# the source NSEvent.h (with the 10.7 scroll API) for this probe only.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
INC=$TMP/B2-scroll-incl/AppKit
mkdir -p "$INC"
cp -f "$ROOT/Frameworks/AppKit/NSEvent.subproj/NSEvent.h" "$INC/NSEvent.h"

"$TOOLS/clang" -c -fobjc-exceptions -fobjc-arc -g -mmacos-version-min=10.15 \
  --sysroot=$SDK -I$TMP/B2-scroll-incl -I$ROOT/Frameworks \
  -o "$TMP/B2-scrollapp.o" "$ROOT/tools/tests/B2-scrollapp.m"
"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot=$SDK --ld-path=$TOOLS/ld64 \
  -F$SYSROOT/System/Library/Frameworks \
  -o "$SYSROOT/usr/local/bin/B2-scrollapp" "$TMP/B2-scrollapp.o" \
  -framework Foundation -framework AppKit -framework CoreFoundation -lSystem
echo "B2: B2-scrollapp built"
